# KiTTY++ features

KiTTY++ is a fork of [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/),
Simon Tatham's telnet/SSH client for Windows. On top of everything PuTTY does,
KiTTY++ adds a large set of convenience and automation features. This page documents
the features built into this 0.85-based port, grouped the same way as on the
original [KiTTY website](https://github.com/cyd01/KiTTY/) by Cyril Dupont.

Each entry has a short description, how to turn it on and a screenshot where
one is available.

AI agentic use cases: [docs/AGENTIC-USE.md](docs/AGENTIC-USE.md) is for the human in control: how to hand work to an AI agent and keep the SSH keys in human hands.
[docs/AGENTS-GUIDE.md](docs/AGENTS-GUIDE.md) is the AI agent's page: klink, kscp and ksftp with the keys in kageant.

**Table of contents**

- **Most requested features**
  - [Sessions filter (folders)](#sessions-filter-folders)
  - [Quick connect (type a host instead of picking a session)](#quick-connect-type-a-host-instead-of-picking-a-session)
  - [Portability](#portability)
  - [Importing old sessions](#importing-old-sessions)
  - [Set values in every session (registry store)](#set-values-in-every-session-registry-store)
  - [Shortcuts for pre-defined commands](#shortcuts-for-pre-defined-commands)
  - [Session launcher](#session-launcher)
  - [Automatic logon script](#automatic-logon-script)
  - [Automatic logon script (RuTTY patch)](#automatic-logon-script-rutty-patch)
  - [Script bridge](#script-bridge)
  - [URL hyperlinks](#url-hyperlinks)
- **SSH and network**
  - [In-terminal (inline) security confirmations](#in-terminal-inline-security-confirmations)
  - [Accept new host keys](#accept-new-host-keys)
  - [Host key update](#host-key-update)
  - [Automatic password](#automatic-password)
  - [Passwords in memory](#passwords-in-memory)
  - [Key-file fingerprint pin](#key-file-fingerprint-pin)
  - [Old and weakly protected key files](#old-and-weakly-protected-key-files)
  - [Private-key usage confirmation](#private-key-usage-confirmation)
  - [kageant: Windows OpenSSH agent integration](#kageant-windows-openssh-agent-integration)
  - [Windows Hello protected keys](#windows-hello-protected-keys)
  - [kageant: forwarding to other SSH agents](#kageant-forwarding-to-other-ssh-agents)
  - [kageant: load keys on startup](#kageant-load-keys-on-startup)
  - [kageant: reorder loaded keys](#kageant-reorder-loaded-keys)
  - [kageant: lock the agent](#kageant-lock-the-agent)
  - [kageant: destination of a key use](#kageant-destination-of-a-key-use)
  - [kageant: FIDO security keys](#kageant-fido-security-keys)
  - [Dark mode](#dark-mode)
  - [Post-quantum key-exchange warning](#post-quantum-key-exchange-warning)
  - [Command-line key generator (kittygen-cli)](#command-line-key-generator-kittygen-cli)
  - [SSH certificates (user and host)](#ssh-certificates-user-and-host)
  - [Port knocking](#port-knocking)
  - [Remote command as an SSH subsystem](#remote-command-as-an-ssh-subsystem)
  - [Reconnect by failure condition](#reconnect-by-failure-condition)
  - [Proxy choice](#proxy-choice)
  - [Workplace proxy mode](#workplace-proxy-mode)
  - [SSH handler (URL/OS integration)](#ssh-handler-urlos-integration)
  - [Applications: the programs that travel with the install, checked](#applications-the-programs-that-travel-with-the-install-checked)
  - [Warning when an unverified agent serves the keys](#warning-when-an-unverified-agent-serves-the-keys)
  - [Busy agent pipe: a set wait, never window messages](#busy-agent-pipe-a-set-wait-never-window-messages)
  - [Trusted agents: foreign SSH agents an administrator accepts](#trusted-agents-foreign-ssh-agents-an-administrator-accepts)
  - [kageant pipe clients: KiTTY++ programs and trusted programs only](#kageant-pipe-clients-kitty-programs-and-trusted-programs-only)
- **Technical features**
  - [Automatic command](#automatic-command)
  - [Force CR/LF on the Enter key](#force-crlf-on-the-enter-key)
  - [Run a locally saved script on a remote session](#run-a-locally-saved-script-on-a-remote-session)
  - [Session logging with timestamps](#session-logging-with-timestamps)
  - [Windows Event Log](#windows-event-log)
  - [Standard output to the clipboard](#standard-output-to-the-clipboard)
  - [Restricted process ACL (-restrict-acl)](#restricted-process-acl--restrict-acl)
  - [Send text to every window (broadcast)](#send-text-to-every-window-broadcast)
  - [Protection against keyboard input](#protection-against-keyboard-input)
  - [Word navigation modifier](#word-navigation-modifier)
  - [AltGr sends Alt](#altgr-sends-alt)
  - [Quick start of a duplicate session](#quick-start-of-a-duplicate-session)
  - [Window title placeholders](#window-title-placeholders)
  - [Host-Title and Window-Title together](#host-title-and-window-title-together)
  - [Serial lines: speed, port, Find speed](#serial-lines-speed-port-find-speed)
- **Graphical features**
  - [An icon for each session](#an-icon-for-each-session)
  - [Send to tray](#send-to-tray)
  - [One confirmation for many windows](#one-confirmation-for-many-windows)
  - [Ctrl+Tab between windows](#ctrltab-between-windows)
  - [Transparency](#transparency)
  - [Roll-up](#roll-up)
  - [Always on top](#always-on-top)
  - [Font management](#font-management)
  - [Line spacing](#line-spacing)
  - [Search the scrollback](#search-the-scrollback)
  - [Lines re-wrap when the width changes](#lines-re-wrap-when-the-width-changes)
  - [Scroll position across a resize](#scroll-position-across-a-resize)
  - [A fixed window position](#a-fixed-window-position)
  - [The window position, per session and per monitor layout](#the-window-position-per-session-and-per-monitor-layout)
  - [Background image](#background-image)
  - [Terminal renderer (Direct2D)](#terminal-renderer-direct2d)
  - [Frame pacing](#frame-pacing)
  - [Synchronized output](#synchronized-output)
- **Other features**
  - [Automatic saving](#automatic-saving)
  - [Non-blocking connection errors](#non-blocking-connection-errors)
  - [Run the clipboard as a command](#run-the-clipboard-as-a-command)
  - [Terminal environment (COLORTERM, TERM_PROGRAM)](#terminal-environment-colorterm-term_program)
  - [What the terminal reports](#what-the-terminal-reports)
  - [The remote clipboard (OSC 52, OSC 5522, far2l)](#the-remote-clipboard-osc-52-osc-5522-far2l)
  - [Notifications from the host (OSC 9, OSC 777, OSC 99)](#notifications-from-the-host-osc-9-osc-777-osc-99)
  - [Program status (OSC 7501) and prompt marks (OSC 133)](#program-status-osc-7501-and-prompt-marks-osc-133)
  - [Contexts (OSC 3008)](#contexts-osc-3008)
  - [far2l keys and mouse](#far2l-keys-and-mouse)
  - [Keys for programs that request them (kitty keyboard protocol, modifyOtherKeys)](#keys-for-programs-that-request-them-kitty-keyboard-protocol-modifyotherkeys)
  - [far2l images](#far2l-images)
  - [Inline images (kitty graphics protocol)](#inline-images-kitty-graphics-protocol)
  - [Inline images (iTerm2 OSC 1337)](#inline-images-iterm2-osc-1337)
  - [Inline images (Sixel)](#inline-images-sixel)
  - [Paste size guard](#paste-size-guard)
  - [In-app updater (Check for updates)](#in-app-updater-check-for-updates)
  - [kscp, WinSCP and FileZilla integration](#kscp-winscp-and-filezilla-integration)
  - [Binary compression](#binary-compression)
  - [Clipboard printing](#clipboard-printing)
  - [Start Cygwin or cmd.exe inside KiTTY++](#start-cygwin-or-cmdexe-inside-kitty)
  - [Local programs (ConPTY)](#local-programs-conpty)
  - [File association](#file-association)
  - [Inherit Default Settings](#inherit-default-settings)
  - [Export all / Import all sessions](#export-all--import-all-sessions)
  - [ZModem file transfer](#zmodem-file-transfer)
  - [File transfers over the session (kitten transfer)](#file-transfers-over-the-session-kitten-transfer)
  - [Menu key shortcuts definition](#menu-key-shortcuts-definition)
  - [PuTTY masquerade mode (KiClassName)](#putty-masquerade-mode-kiclassname)
  - [New command-line options](#new-command-line-options)
  - [Report of Windows features missing on an old Windows](#report-of-windows-features-missing-on-an-old-windows)
  - [Crash log for bug reports](#crash-log-for-bug-reports)
  - [A 32-bit build](#a-32-bit-build)
  - [The programs refuse to start under a foreign name](#the-programs-refuse-to-start-under-a-foreign-name)
  - [The application notification](#the-application-notification)
  - [Where the helper programs live](#where-the-helper-programs-live)
  - [A note on a session](#a-note-on-a-session)
  - [The configuration window remembers its state](#the-configuration-window-remembers-its-state)
  - [The KiTTY++ Settings tree](#the-kitty-settings-tree)
  - [Group Policy: centrally managed settings](#group-policy-centrally-managed-settings)
  - [A portable copy and the way back into the registry](#a-portable-copy-and-the-way-back-into-the-registry)
  - [A session note at login](#a-session-note-at-login)
- **Bonus**
  - [Hidden text editor](#hidden-text-editor)
- [Differences vs classic KiTTY: retired and revived kitty.ini settings](#differences-vs-classic-kitty-retired-and-revived-kittyini-settings)
- [Credits](#credits)

---

## Most requested features

### Sessions filter (folders)

KiTTY++ files saved sessions into folders, for example one folder per machine, per environment or per type of application. A dropdown in the Session panel picks a folder. The saved-session list then shows only the sessions in that folder. Typing in the Saved Sessions field filters the visible list. Prefix and token matches rank before substring matches. While searching, folder names are shown in brackets. The root list shows every session, so there each session in a folder is marked with its folder in brackets. Sessions in no folder are not marked.

**How to enable:** Automatic in KiTTY++ mode. The Session panel shows a **Folder** dropdown that filters the saved-session list to one folder, plus New folder / Delete folder controls. To create a folder, pick the **`<new folder...>`** entry at the top of the dropdown, type the name and click *New folder*. To rename a folder, select it, type the new name over it and click *Rename* (the button relabels itself). The sessions in it move with it. Deleting a folder that holds sessions brings up a question where they go: the root (preselected) or any other folder. The sessions are not deleted. Sessions in no folder live in the root list, shown as **All sessions (root)**. The root is not a folder and cannot be deleted. Its label can be renamed: select it, type a new label over it. The button then changes to *Rename* to confirm the action. Typing the built-in label back restores it. The label is cosmetic: no session or setting is moved or changed by it. It is stored as `RootFolderLabel`, in the registry or in kitty.ini's `[KiTTY]` section, depending on the save mode. To search within the active folder filter, type in the Saved Sessions field. Up/Down moves into the filtered list. Enter loads or starts the highlighted visible session. **Ctrl+F** anywhere in the config window (from any settings panel, or right after starting a session with Enter) jumps back to the Session panel with the search field focused and its content selected, so typing starts a new search. **Ctrl+G** does the same but searches *everywhere*: it first drops the folder filter back to the root list, so the search covers every saved session, not only the selected folder. Nothing is loaded, moved or re-filed by it. Only the folder filter changes. The two buttons differ in where the session opens. **Open** opens the chosen session in the current window and closes the config box. **Start** starts it in a new window and keeps the config box open for the next one. Enter in the session list or in the name field acts like the default button: Open, or Start with `dblclick=start` (Application > Config Window > Session Panel, "Double-click a session to"). For the classic behaviour where typing never narrows the list, set `filter=no` in the kitty.ini `[ConfigBox]` section.

<img src="docs/features/img/session_list_classic.png" width="585" height="432" alt="Sessions filter (folders): the folder dropdown on Production\Web, with web02 loaded">

*See also: [How session folders work (PDF)](docs/features/kitty-folders_list_feature.pdf)*

**Browsing folders as rows instead of using the dropdown (optional).** Set
`foldernavigation=yes` in the `[ConfigBox]` section of kitty.ini. Folders
then become **rows of the saved-session list** instead of dropdown entries,
the way a file manager shows directories. The dropdown is removed in this
mode: one way to change folder per window is enough.

In this mode the list shows the folders of the current level first, drawn as
`work/`, then the sessions. Double-click a folder row or press Enter on it to
step inside. The `..` row at the top goes up one level. Folders nest (see
*Folders are nested paths* below). The root itself lists only the
sessions in no folder. All other sessions are reached through their folder.
This is the main difference from the classic root list, which shows every
session and marks the filed ones in brackets.

<img src="docs/features/img/session_list_rows.png" width="585" height="432" alt="Folder navigation mode: the root lists its folders as rows, then the sessions in no folder">

- **Create a folder:** type the name in the session-name box and press
  **New folder**, which sits beside *Save*. No arming step is needed. Creating a
  folder steps into it.
- **Rename a folder:** select its row. Its name appears in the session-name box
  and the *Save* button relabels itself to **Rename**. Type the new name over it
  and press the button. Every session in the folder moves with it. Selecting
  anything else, stepping in or out, or pressing Ctrl+F/Ctrl+G ends the rename
  and the button returns to *Save*.
- **Delete a folder:** *Del folder* acts on the current folder. When it
  holds sessions, a question offers where they go (the root preselected). The
  sessions are kept. Subfolders keep their place below the destination.
- **Search across folders:** in this mode the root list holds only the sessions
  in no folder, so
  **Ctrl+G** matters more than in the classic mode. It searches every folder
  and marks each result with its folder: `beta [work]`.
- **Right click, F2, Del, Backspace:** a right click on a row offers the
  panel's actions for it. A session: *Load*, *Rename...*, *Delete*. A folder row:
  *Open*, *Rename...*, *Delete* (that folder, not the current one). `..`:
  *Open*. F2 renames and Del deletes the selected row the same way. A
  session's Delete requires confirmation first, as in Explorer. So does
  the **Delete** button beside the list (Application > Config Window >
  Session Panel > *Require confirmation before deleting a session* turns
  that off).
  Backspace goes up one level. The menu, F2 and Del work in the classic mode too.

**Session files KiTTY++ cannot use are marked red.** A session name is an ANSI
string. A folder-store file whose name lies outside the Windows code page (in
Cyrillic, for example, on a Western Windows) is listed in red, with `?` for the
characters that do not fit. Its tooltip states that it needs renaming. Its
right-click menu offers *Show in Explorer* and *Rename...*. *Rename...* renames
the file in place to a name in ANSI characters (the box shows the file's real
name). A folder with such a name is a red row too (`??????/`). Its sessions
cannot be reached until it is renamed the same way.

Two files can also stand for one session name: an old KiTTY file
`srv%20(web).ktx` beside `srv (web).ktx`. One rule decides which file the name
means, for the list, opening, saving and kageant alike: an older layout
while one exists, else the file under today's spelling, else the first by
name. The other
file is a red row under its real file name ("Two files for one session name:
this one cannot be opened until it is renamed"), with *Show in Explorer* and
*Rename...*. *Rename...* gives that file a session name not in use yet. A
terminal opened for such a session reports this in a yellow NOTE line at its top
and in the Terminal Window's Event Log, with the file it opened and the other
one.

Turning the setting off restores the classic dropdown exactly as it was, with
every session in its place. The setting changes the view of the folders,
not where the sessions are stored. The setting is off by default.

**Folders are nested paths.** A session's name is its folder path plus
its name, `Linux\web\srv01`, in both stores. The registry keeps one key per
session. The folder store keeps one file in nested folders
(`Sessions\Linux\web\srv01`), which suits a session folder kept in Git. The
same name can exist in two folders. Inside a folder its subfolders are rows
and `..` goes up one level. *New folder* creates the folder in the current
folder: inside `network` it creates `network\test`. A name typed and saved
inside a folder is saved in that folder. Renaming or deleting a folder moves
its subfolders with it, keeping their place below the new one. A session that
moves keeps its saved password, its jump list entry and its launcher entry.
Sessions that use it as SSH jump host are updated and listed afterwards. A
session's `Folder=` value is still written, matching the path. When the two
disagree, the path wins and the next save corrects the value. Sessions filed by
their `Folder=` value only (saved by an older version) keep working by their
bare name. A registry session whose name contains `\` is a session in a
folder: `DOMAIN\user` or `prod\db01` saved by an earlier version is read as the
session `user` in folder `DOMAIN` (`db01` in `prod`). It is listed inside that
folder. Its `Folder=` value is ignored and corrected on the next save.
`-load DOMAIN\user` still loads it.

`-load Linux\web\srv01` loads by path in both stores, in kitty.exe and in klink, kscp and
ksftp alike. The same applies to `@name`, a `kitty://Linux/web/srv01` link and an SSH jump host field. A
bare name (`-load srv01`) loads the one session of that name. When several
folders hold one, `-load` stops with an error that lists them and exits with
code 1. A jump host fails the connection. Neither guesses. The name is
never looked up as a host name.

**Folder store: only session files are listed.** A file counts as a session
when it holds a `HostName` or `Protocol` setting, in either file format
(`Key=value` or classic `Key\value\`). Dot-files and dot-folders (`.git`,
`.gitignore`) are never read, so a README or a log beside the sessions
stays out of the list. Session file names are escaped per folder level: `:`
and the other characters Windows refuses, a leading dot, a trailing dot or
space and device names such as `CON` or `COM1` are written as `%xx`.
A file name with another escape (old KiTTY's or PuTTY's `%20` for a
space, a `%` typed by hand) is listed under its decoded name, opened under
it and saved in place under its old file name.
`[KiTTY] fileextension` (old KiTTY's key, read the same way) adds an ending
such as `.ktx` to every session file. It keeps session files apart from other files
in the folder (Application > KiTTY++ Settings > Storage & Backup, *Session
File Extension*. Default: none, as in old KiTTY, but `.ktx` in a new store). The list
shows the names without it. A file without it is still
listed and gets it on its next save. Changing it offers to rename the
existing files once. It is also the file type registered for double-clicked
session files. For tools that generate a session folder themselves,
[docs/SESSION-FOLDERS.md](docs/SESSION-FOLDERS.md) has the layout, the name
escaping, the file format and the registry counterpart.

**Folder store: a settable host-key folder, classic KiTTY's putty.conf
taken over.** Storage & Backup, group "This KiTTY++", has a
**Host Keys Folder** field with a folder picker (`[KiTTY] sshhostkeys`. In the
registry store it shows the registry key, read-only). Below it, **Host Key
File Extension** (`hostkeyextension`, old KiTTY's key as well. Default: none,
`.khk` in a new store with no host keys yet)
adds an ending such as `.khk` to host-key file names. Its Apply renames the
existing host-key files at once. Either ending changed in kitty.ini by hand is
offered as a rename at the next start of the configuration window, one
question for both. After No, host keys under an old ending are not read. A
host-key file that arrives later without the ending is renamed when its host is
first used. Where both names exist, the file with the ending is read. A
putty.conf's `Sessions`, `sessionsuffix`, `SshHostKeys` and `keysuffix` are
copied into kitty.ini once (as `sessions`, `fileextension`, `sshhostkeys` and
`hostkeyextension`). From then on kitty.ini applies. putty.conf itself stays
unchanged. 0.85.1.13 stored the endings as `sessionsuffix` / `keysuffix` in
kitty.ini: they are copied over the same way and removed.

**Folder store: owner-only access rights.** A folder or file KiTTY++
creates in a folder store outside the user profile gets access for the user,
SYSTEM and Administrators only. A share on a Windows server's NTFS takes them
too. On FAT or a share without access rights, a notice and event 904 report
that the rights are not set. On an NTFS USB stick they only keep out other
users of the same PC, not someone who holds the stick.

**Manage Sessions.** *Manage...* (under *Del folder*, beside the comment
field. At the list's foot when the list is tall enough) and Application >
Migration > *Manage Sessions...* open a separate window: the folder tree on
the left, *Folder root* at its top and the selected folder's sessions
on the right, with no buttons along its foot. It opens at its last position and size, for
each monitor layout and always fully on a screen. Ctrl+click picks single sessions, Shift+click a range, Ctrl+A the
whole folder. *Move to...* offers the destination in a tree. Dragging the
selection onto a folder of the tree does the same. As in Explorer, F2 renames
the selected session (in the list) or folder (in the tree) and Del deletes it
after a confirmation. Esc closes the window. Every move is one step that carries the saved password, the jump list and
launcher entries and the sessions that use a moved one as SSH jump host.
These are listed afterwards. A name that already exists at the destination
moves nothing. The box lists the clashes. The window does not block the
configuration window. It reads the store again when it gets the focus back
after a change made in the configuration window.

While dragging, the pointer carries the session's name (or "3 sessions") and
the target folder is highlighted. A closed folder opens after a short
hover, so a drop into a subfolder works. The tree scrolls at its edges. Esc
ends the drag. A folder can be dragged too (into another folder, or onto
*Folder root*). It moves with everything in it after a confirmation.
A right click on the sessions offers *Start Sessions* (each in its own
terminal), *Edit...* (one session: loaded into the configuration window it
was opened from), *Move to...*, *Copy to...* (a copy in another folder, numbered
`-1`, `-2` when the name is taken there), *Rename...*, *Clone* (a copy in the
same folder with the name `name-1`, `name-2`, ...), *Delete* (with a confirmation) and
*Select All*. A right click on the tree offers *New folder...*, *Rename...*
and *Delete*. Sessions filed by their Folder value only move to their folder path with Application > Migration > *Session Folder Alignment...*. `kitty.exe -manage` opens Manage Sessions alone, without a configuration window behind it. Its *Edit...* opens the configuration window in the same process on the selected session. There *Open* starts the session in a new process and *Close* returns to Manage Sessions. The launcher can open it on a double click of its tray icon (Application > KiTTY++ Settings > Launcher). Tab into the list shows the focus on its first session at once.
An empty folder's list reads "No sessions in this folder". Enter starts the
selected sessions, a double click the session clicked. Enter in the tree moves to
the folder's first session.

**Session tags** (hknet/KiTTY#60). A tag is the name of a group of sessions that are
started together, such as `lab` or `switches`, in any folders.
A session can carry any number of tags (`Tags=lab,switches`). Session > Startup
> *Session Tags* lists the session's tags, each in its own colour, with
*Remove* (or Del). *New tag:* offers every tag already in use. *Add* or
Enter adds one. In Manage Sessions, *Tag Editor...* shows the tag pane beside
the list (the window widens by it and remembers it): every session carrying
the tag chosen in *Tag:*. *Launch* starts them all, from ten
sessions on after a confirmation. Sessions dragged from the list onto it get
the tag. Del or *Remove from Tag* removes it after a confirmation. The
window reopens on the last tag.

<img src="docs/features/img/manage_sessions.png" width="728" height="268" alt="Manage Sessions">

**A manual order.** A folder or a session dragged between two rows keeps that place. The line between the rows shows where it lands. A pin marks every row with a place of its own. *Reset Order* in a folder's right-click menu forgets the places of that level. The configuration window, the terminal's Saved Sessions menu, the launcher and kageant show the same order. The folder store keeps it in a `.kittyorder` file per folder, a text format a tool can write: [docs/SESSION-FOLDERS.md](docs/SESSION-FOLDERS.md).

**Session icons** (hknet/KiTTY#62). With *Show session icons in KiTTY++* on Application > KiTTY++ Settings > Appearance (`[KiTTY] sessionicons=yes`, off by default), the launcher's session menu, Manage Sessions and the Session panel's list show each session's icon in front of its name. This is the icon its terminal window shows (Window > Title & Icon), or the default icon when the session sets none. In dark mode a file `<name>.dark.ico` beside the session's `<name>.ico` is shown instead, when it exists. Without one the icon stays as it is. In Manage Sessions the pin of a session with a place of its own then follows its name, as in the folder tree. Screen readers read the names as before: the icons are pictures beside the text. The numbered icons (Window > Title & Icon, 2-52. 0 and 1 are the default) come from `kitty++.icl` beside `kitty.exe`: symbols for servers, databases, clouds, firewalls, consoles and more on coloured tiles, computers in seven colours (3-9) and the digits 0-9 (41-50), drawn from Microsoft's Fluent UI System Icons (MIT). 51 and 52 are two earlier designs of the program icon. **Choose...** beside the number shows them with their numbers. The *External icon file* also takes an icon library (`.dll`, `.icl`, `.exe`): the number picks the icon in it. **Choose...** then shows that file's icons. Windows XP shows no icons in the launcher's menu.

**Arrange.** Sessions saved by an older version are filed by their `Folder=`
value and keyed by their bare name. *Arrange...* moves each of them to its
folder path (`srv01` with `Folder=Linux\web` becomes `Linux\web\srv01`), with
the same carrying-along as a move. The registry store is backed up first. In a
folder store the files move into subfolders of Sessions, which Git shows
as one commit of moves. A session whose folder path another session already
has (the list shows two sessions of one name in one folder) stays as it is.
The others move. The result lists the taken paths. When the configuration window opens on a store with
such a clash, *Arrange now* / *Later* is offered once. After *Later* the box
states that Arrange is in Manage Sessions. Without a clash there is no offer.

**Deleting a folder that holds sessions** brings up a question where they go: a droplist with
*All sessions (root)* preselected, or any other folder. Subfolders move along
and keep their place below the destination. A name already taken there stops
the delete before anything moves and lists the clashes, so another folder can
be chosen. An empty folder is deleted without a question.

**Folders in the menus.** A terminal's **Saved Sessions** menu (the window's
system menu, or right-click on the title bar) groups sessions into a submenu per
folder, with the root-level sessions below them. The tray launcher's menu has always
done the same. This is independent of `foldernavigation`: the menus group
either way.

**kageant's Saved Sessions.** The kageant tray menu's **Saved Sessions** has
the same submenu per folder, nested as the folder tree, sorted by name with
numbers in order (`k8` before `k78`). It reads the store kitty.exe uses: the
session folder when kitty.ini sets `savemode=dir` (`sessions=` and
`fileextension=` included), the registry otherwise. It starts the chosen
session by its full path (`Linux\web\srv01`). It lists up to 3584 sessions.

### Quick connect (type a host instead of picking a session)

The configuration box opens with the last used session. This suits work from a list of saved sessions. For connections by typed address (a room full of switches, a lab, any host not worth saving) it is the wrong starting point every time: the settings belong to whichever host was visited last. The only way back to a known state is to load *Default Settings* by hand before each connection.

Quick connect starts from **Default Settings** instead, with the cursor already in *Host Name (or IP address)* and its contents selected. An address typed over the old one opens with Enter.

**How to enable:** load **Default Settings** once. KiTTY++ remembers it like any other session, recognises it at the next start and stays in quick connect until a different session is loaded. The mode ends when another session is loaded. There is no switch to toggle back and forth. Typing an address into an unsaved session records nothing, so the mode survives connecting. To make it permanent, put `loadlastsession=no` in the `[ConfigBox]` section of `kitty.ini`. See [docs/KITTY-INI.md](docs/KITTY-INI.md). `kitty.exe -quickconnect` opens the configuration box on Default Settings, ready for a host. kageant's tray menu entry **Quick Connect**, the Start menu entry **KiTTY++ Quick-Connect** and the launcher's tray icon double-click (when **Application > KiTTY++ Settings > Launcher > Tray icon double-click opens:** is *Quick Connect*) do the same. For a serial line see [Serial lines: speed, port, Find speed](#serial-lines-speed-port-find-speed) (Quick Connect Serial).

**Application > Config Window > Session Panel > Show "Default Settings":** sets where the saved-session list shows **Default Settings**: *always* (the default), *never*, or *only in root* (at the top level of the list, not inside folders) (`[ConfigBox] defaultsettings=yes|no|root`). When hidden, the entry still exists as the template every new session starts from. **Reset Default Settings** on the same panel rewrites it with the KiTTY++ defaults after a confirmation. Everything set there is lost. To keep it, load it first and save it under another name. Saved sessions do not change.

(no screenshot)

### Portability

By default KiTTY++ stores its configuration in the Windows registry. In **portable mode** it keeps normal KiTTY++ runtime state next to the executable/config directory instead. KiTTY++, its sessions and its SSH trust cache then fit on a USB stick. Saved sessions are one file each, at their folder path (`Sessions\Linux\web\srv01`). SSH host keys, SSH host CAs, the random seed, recent-session state and the update-check cache are file-backed as well.

**Protecting passwords in portable mode:** the first time a portable install saves an auto-login or proxy password, it offers to set a **master password**. It encrypts saved passwords so the store *does* move between machines. **The master password is never stored and cannot be recovered. A forgotten master password means the passwords it protected are lost** (clear and re-enter them). To supply it non-interactively, use `-masterpwfile <file>` (kitty.exe, kitty_portable.exe and the command-line tools. Anywhere on the command line, `-load` included): the first line of a file **only the user can read**. Owner: the user, Administrators or SYSTEM. No other account or group may have read access. This is the check Windows OpenSSH makes on a private key. A file others can read, or one on a FAT/exFAT drive such as a USB stick, is refused with the reason and the `icacls` fix. The master password therefore cannot travel on the stick beside the store it protects. Cancel the offer and the password is not saved (a password stored before stays as it was). **Use DPAPI (this PC only)** in the same box protects passwords for the current Windows account instead. They will *not* decrypt on another PC. This choice is kept in this PC's kitty.ini. While the store is locked, a save never changes a stored password: it keeps the stored one and reports it. The same applies when Windows (DPAPI) cannot encrypt a password, in the registry or in a portable store: the stored one stays, never the plain password. `[KiTTY] PortablePasswordProtection` settles the choice up front. `dpapi` always uses DPAPI and brings up no question (it cannot be combined with `-masterpwfile`). `legacy` keeps the classic plaintext form (not recommended: the passwords are not protected).

**Where the master password lives:** in a `Security` folder inside the portable store, next to the sessions. The whole folder moves to another PC and still works. For several portable copies that share one master password, copy that `Security` folder into each of them.

**Turning the master password off and why KiTTY++ may keep requiring it.** Switching protection off (`[KiTTY] PortablePasswordProtection=dpapi`) changes what is written **from now on**. It does not rewrite what is already saved. Each stored password carries its own marker of how it was protected. Passwords saved earlier therefore stay master-password-protected. KiTTY++ still requires the master password when one of those sessions opens. Each session converts itself the next time it is **saved**, so the prompts fade as sessions are used and saved again. A session that is rarely saved keeps requiring it.

**Master password hash (Argon2id).** Application > Security > Master Password, `[KiTTY] masterpasswordmemory` (KiB) and `masterpasswordtime` (ms): the memory and the time per unlock of the hash that derives the key from the master password. More memory: higher cost per guess for an attacker with a copy of the store.
- Presets: 64 MiB 0.5 s, 256 MiB 1 s, 1 GiB 1 s, 1.5 GiB 2 s, 2 GiB 2 s. Custom: 64 MiB to 64 GiB on 64-bit, to 1.5 GiB on 32-bit. Time 0.1 s to 10 s.
- Default for a new store: 1 GiB, 1 s on 64-bit. 64 MiB, 0.5 s on 32-bit.
- Existing store: keeps its value. Changed value: stored passwords re-encrypted at the next unlock.
- Above 1.5 GiB: every PC that opens the store needs the memory at every unlock.
- Not enough memory: message box, stored passwords locked, no wrong-password count, store not changed.
- Export bundles: 64 MiB, independent of the setting.
- Folder store above 256 MiB: not readable by KiTTY++ 0.85.1.24.

To convert everything in one go, use **Export all…** followed by **Import all…** into the same store. Imported passwords are protected again by the store they arrive in, which is DPAPI after the switch. That covers named proxies as well as sessions. With `PortablePasswordProtection=dpapi`, KiTTY++ does not prompt for the master password at startup. A password still protected with it brings the prompt when its session is used. Delete the exported folder afterwards. While it exists it holds every one of those passwords, protected only by the password given to the export.

**A forgotten master password cannot be recovered.** It is not stored anywhere. The protected values carry everything needed to check a password but nothing that can reveal one. No setting, button or reinstall can recover them. The only remedy is to clear those passwords and type them in again. KiTTY++ deliberately offers no "remove protection" button: such a button could only destroy the passwords it was protecting.

**Command-line tools use the same store:** `klink`/`kscp`/`ksftp` find the `kitty.ini` the way kitty.exe and kageant do (`KITTY_INI_FILE`, else beside the exe, else `%APPDATA%`). When it sets `savemode=dir`, or a portable layout sits beside it, they load sessions and check host keys in that folder store, with its file endings, instead of the registry. To make one call use the registry anyway, point `KITTY_INI_FILE` at an ini without `savemode=dir`. A loaded session's **stored password** logs in, as in kitty.exe: once, after key and agent, unless `-pw`/`-pwfile` is given. If it is refused, the console prompt follows (under `-batch` the tool stops). Default Settings' password is never used. Passwords a **master password** protects are unlocked there too. Interactively the tool prompts on the console (no echo, three tries). For scripts: `-masterpwfile <file>` (the permission check above) or `-masterpwfile -` (first line of standard input. klink passes the rest on to the server). Under `-batch`, or with no console for the prompt, a missing or wrong master password stops the tool. Tools KiTTY++ starts itself never need it.

**`KITTYPP_DIR`:** every program of the suite sets this environment variable to its own folder when it starts, fresh each time. `%KITTYPP_DIR%\…` in a file or folder setting therefore follows a USB stick to another drive letter. Programs it starts inherit it.

**How to enable:** Use the dedicated **kitty_portable.exe** (defaults to file mode), or place a `kitty.ini` next to `kitty.exe` containing `[KiTTY]` then `savemode=dir`. The release includes `kitty.ini.example` as a commented, inert starting point. Copy/rename it only for an active config file.

(no screenshot)

### Importing old sessions

**First run: existing PuTTY sessions are imported.** The first time KiTTY++ starts on a machine where it has no settings of its own but PuTTY does, it copies PuTTY's sessions into its own store. The list therefore starts with the familiar sessions, not empty. PuTTY is left untouched: it is a copy. If KiTTY++ finds one of its own backups from a previous install, it restores that instead. This happens once, silently, in registry mode. The panel below brings sessions over by hand at any later time.

**Application > Migration** lists the sessions in the old KiTTY (`9bis.com`) and PuTTY registry hives and copies the selected ones into KiTTY++'s own store. The panel appears only when such a hive actually holds sessions.

**Application > Migration > (old) KiTTY Folders** does the same for sessions kept in files, written by an old KiTTY or by this one. Point it at a folder (a portable KiTTY, a copied `Sessions` directory) and press Scan. Every session file in it and its subfolders is listed with its path and state. Only real session files are listed, so a README or a log beside them stays out. A **Suffix to remove from file names** field, filled in from the old store's putty.conf, shows the names as they will be imported. Pick the target folder (`KiTTYimport` is offered). **Assign to selected** gives selected rows another folder. **Import selected** then copies them. Nothing is overwritten: a taken name becomes "name (folder)". A password this KiTTY++ cannot decode is left out instead of blocking the session.

- **The old store is never changed.** An import takes a copy. The original stays where it is and can be imported again.
- **An existing name is never overwritten.** The copy is called `work (PuTTY)` or `work (old KiTTY)`, numbered if that name is already taken as well.
- **Settings this version no longer has are not carried over.** The import reports them when it finishes.
- **Saving under a name an old store has** does not touch the old store either. The new session is written to the KiTTY++ store and hides the old one from then on. If the old stores are shown in the list, Save first brings up a question that states exactly that. A name that exists in the KiTTY++ store and was not loaded gets the usual "replace?" question instead.
- **Loading by name follows the same switch.** While the old sessions are hidden, a name that lives only in an old KiTTY or PuTTY hive is not found by `-load`, `@name`, the launcher, or the command-line tools `klink`/`kscp`/`ksftp`, just as it is not shown. With the default `auto`, the old stores retire themselves for loading too, from the day this KiTTY++ has sessions of its own. Import the sessions still in use, or set `showforeignsessions=yes` to keep loading them. The importer above always sees both hives, whatever the switch.

Two settings are left behind deliberately:

- `OSC52WarnBeforeClipboardSync` meant "warn before a host writes to the clipboard", so its usual value of *off* meant hosts could write to it silently. This version brings up the question once per session instead. Carrying the old value across would switch remote clipboard writes on for every imported session.
- `CheckUpdateStartup` belongs to the installation now (`[KiTTY] checkupdate` in `kitty.ini`), not to a session.

`SaveWindowPos` **is** carried over. It is called `SetWindowPos` now. A session that still has the old name is read through it, on import and on an ordinary load. A pinned position that is off-screen is moved onto the nearest monitor, so an old session cannot put a window out of reach.

(no screenshot)

### Set values in every session (registry store)

A file `KiTTY.ses.updt` beside kitty.exe holds value lines as in a `.reg` file (`"TermWidth"=dword:00000064`). At the next start KiTTY++ writes `KiTTY.ses.updt.reg`, one section per saved session (Default Settings included) with those lines and deletes the `.ses.updt`. Importing the `.reg` (a double click, or `reg import`) sets the values in every one of them, also where a session has its own value. A line `"TermWidth"=-` deletes the value from every session instead. Sessions saved after that start are not in it. The sessions are read from the registry: with a portable store the `.reg` holds no sections.

### Shortcuts for pre-defined commands

KiTTY++ keeps a list of user-defined commands in a **User Command** submenu of the KiTTY++ menu (right-click the title bar, or hold Ctrl and right-click anywhere inside the window). The submenu appears only when at least one command is defined. An empty `Commands` key means no menu entry at all. Each command gets a keyboard shortcut automatically (Ctrl+Shift+A, Ctrl+Shift+B and so on, in the order the store lists them. The menu label shows the letter of each command). The number of commands is not limited. Commands can be defined globally, per saved session or per session folder. If the shortcuts clash with another program running inside the window (for example Midnight Commander), turn them off with `shortcuts=no` under a `[KiTTY]` section in `kitty.ini`.

**How to define them.** There is no editor for this yet. The commands live in the
settings store and are edited by hand.

In registry mode (the default), each command is one **value** under a `Commands`
key. The value *name* is the menu label. The value *data* is the text sent:

| Scope | Key |
|---|---|
| Global | `HKCU\Software\kapper.net\KiTTY\Commands` |
| Per folder | `HKCU\Software\kapper.net\KiTTY\Folders\<folder>\Commands` |
| Per session | `HKCU\Software\kapper.net\KiTTY\Sessions\<session>\Commands` |

The data is tried as a **filename** first. If it points to a readable file, every line
of that file is sent in turn. Otherwise the text itself is sent. Either way it
goes through the same send-text path as the other KiTTY++ shortcuts, so `\n` sends
Enter. Session keys use the escaped session name (spaces become `%20`).

In portable / `savemode=dir` mode the same lists are files under
`<configdir>\Commands` (and `Sessions_Commands\<session>`), one command per line
in the form `label\command\`. The trailing backslash is required. **Accelerators
are not assigned in this mode**: the directory reader builds the menu without
them, so the commands are click-only.

**About the Ctrl+Shift+letter accelerators.** The first 26 commands get one each,
in the order the store enumerates them. That is not necessarily the order of
creation. It can shift when a command is added or renamed. The menu label
shows the letter a command actually has. Trust the label, not a count. A
letter with no command behind it is left alone. An explicit binding in
`[Shortcuts]` always wins over the accelerator, so a binding such as
`eventlog={CONTROL}{SHIFT}L` is not swallowed. To turn the whole
mechanism off, set `shortcuts=no` in the `[KiTTY]` section of `kitty.ini`.

<img src="docs/features/img/menu_usercommands.png" width="672" height="601" alt="User commands with their Ctrl+Shift shortcuts in the terminal menu">

### Session launcher

The session launcher opens saved sessions without the configuration box. It lives in the system tray and lists the sessions in menus and submenus that mirror the session folders, with the backslash (\) as the separator. By default it builds its menu from the saved sessions and writes nothing. The menu can also be arranged by hand and kept fixed (`[Launcher] reload=no`). Its **Open Sessions** menu hides and unhides running sessions, removing them from the desktop and taskbar when too many are open at once. When the launcher detects a newer KiTTY++ release, the tray tooltip shows the available version and the launcher menu shows a disabled **Update available: KiTTY++ ...** line. The notice is therefore not lost if Windows suppresses a tray balloon.

The launcher lists up to 4096 sessions. Past that, the menu ends with **(N more sessions not shown)**. A left click on its tray icon opens the menu at once. A double click opens a new configuration box, Manage Sessions or Quick Connect (**Tray icon double-click opens:** on Application > KiTTY++ Settings > Launcher. A running launcher follows a change at once). A click on the icon while its menu is open closes the menu. **Global hotkey:** on the same panel (e.g. `Ctrl+Alt+K`, `[Launcher] globalhotkey`) does what the double click does, from any program. **Apply** beside it stores it only when the combination is free (or the running launcher already holds it as this hotkey). Otherwise it reports the reason. Typing alone stores nothing. Empty + Apply removes it. A session hotkey with the same combination loses it to the global one. The launcher's conflict balloon lists that session. Both tray menus open beside the icon, away from the taskbar edge. Without a visible icon they open at the pointer.

A right click on a session folder inside the open menu offers **Open all ... sessions in** that folder: the sessions directly in it, not those of its subfolders. More than eight sessions require a confirmation first. They start one after the other. A right click on a saved session in the menu offers **Open in WinSCP** and **Open in FileZilla**, each when it is installed. The same from the command line: `kitty.exe -load <session> -winscp` or `-filezilla`.

The **Open Sessions** menu (a right click on the tray icon opens it directly) lists every open KiTTY++ window. Its label counts them: **Open Sessions (12, 7 hidden)**. Each entry shows the saved session (`user@host` for a window opened without one) with the live window title after it: `prod-db - root@db1: ~`. Hidden windows come first, then the visible ones, alphabetical within each group. A visible window is ticked. A hidden one carries a round bullet. Windows draws both, so they follow the light or dark menu theme. Choosing an entry hides or shows its window. **Hide all** and **Unhide all** do that for all of them. A window sent to its own tray icon is listed as hidden. Choosing it brings it back from the tray. A window whose session is over (connection closed or lost, window still open) shows **(disconnected)** after its entry and stays selectable, so it can be restarted. Above 25 windows, the windows of sessions filed in a folder move into one submenu per folder. An entry whose first letter is unique in its menu has that letter as its keyboard key. **Terminal Name...** in a terminal's system menu (**Window**) gives one window its own name. The name is shown in front of the window title (so on the taskbar too) and in front of its entry in Open Sessions: ten windows to one jump host read `db - jump - ...`, `web - jump - ...`. The name lives with the window and is not saved. `-winname <name>` sets the name from the command line. The name reaches the far end as `%KITTY_WINDOW%`. An unnamed window sends the session name there instead: `db` for the first window, `db-2`, `db-3` for the next, the lowest number free among the session's open windows, kept across a Windows restart (`-winslot <n>`). The session's **Terminal Name base** (Connection > Login > Environment) replaces the session name in it and is never displayed. `%KITTY_WINDOW%`, `%KITTY_SESSION%`, `%KITTY_USER%`, `%KITTY_HOST%`, `%KITTY_PORT%` and `%KITTY_HWND%` are replaced on every connect in the environment-variable values (the server needs `AcceptEnv KITTY_*`), the SSH remote command and the auto-command. **[docs/TERMINAL-REATTACH.md](docs/TERMINAL-REATTACH.md)** describes how a window lands back in its own tmux, screen, abduco or zellij session after a drop or a reboot: server side, KiTTY++ side, with or without changes to `sshd_config`. A right click on a window's entry in Open Sessions offers the same **Terminal Name...**. This is how a hidden window gets a name. **Show one window at a time** changes the effect of choosing a window. Ticking it keeps the topmost visible window and hides the others at once. While it is ticked, the chosen window is shown and every other KiTTY++ window is hidden. The list then works as a switcher between sessions that share one place on the screen. **Show next window on close**, below it, brings up the window shown before when the current one is closed (or the first entry of Open Sessions). Both settings last until the launcher exits.

A hidden window has no taskbar button and no tray icon, so it does not depend on the launcher. When the launcher is killed or crashes, every window it hid shows itself again after 3 seconds. **Application > KiTTY++ Settings > Launcher** sets that delay (`[Launcher] unhideafter`). 0 keeps hidden windows hidden until a launcher is started again, which lists them.

**How to enable:** Run **`kitty.exe -launcher`** to open the tray launcher with the saved sessions, or use **Start Launcher Now** at the bottom of **Application > KiTTY++ Settings > Launcher**. **Start Launcher at Login** there (the same setting as **Start at login** in the launcher's menu) starts it with Windows.

To keep a session out of the launcher menu but in the normal session list, tick **"Hide this session from the launcher"** on the session's **Session > Startup** panel (Launcher configuration).

A favourite session can have a **global hotkey**, set in the session's **Session → Startup** panel. The hotkey is registered only while `kitty.exe -launcher` is running. When a session is saved, a running launcher is notified and refreshes its registered hotkeys automatically. The same panel has a check button that reports whether the combination is available or already reserved by Windows or another application. It also lists any saved session already holding the combination. When two sessions claim one hotkey anyway (after an import or a save), the launcher shows a balloon at startup with the session that got it. Clicking the balloon opens that session's settings.

<img src="docs/features/img/config_hotkey.jpg" width="585" height="497" alt="Global hotkey">

<img src="docs/features/img/ex_launcher.png" width="599" height="300" alt="Session launcher: the tray menu with a folder open">

### Automatic logon script

KiTTY++ answers a server's login prompts with a challenge-and-response script. The script is a plain text file of alternating lines: a piece of text the server prints (such as `login:` or `password:`), then the text KiTTY++ sends in reply. This automates logins over passive protocols like telnet, where the user name and password are sent as text. It cannot handle SSH authentication: SSH builds authentication into the protocol instead of exchanging plain prompts.

The script is stored with the session and protected at rest, the same way as a stored password. The configuration box shows and edits it in the clear: one entry per line, expected text and reply alternating.

**How to enable:** Configuration > **Connection > Login**, *Login script*: type the lines directly, or use **Load from file** to read an existing script. **`kitty.exe -loginscript <file>`** sets it on the command line. It runs on connect, on **Restart Session** and on every automatic reconnect.

This script and the **rutty** scripting under *Session → Scripting* both watch the server output. If both are configured, KiTTY++ shows a warning and runs the login script first. Use one or the other per session.

(no screenshot)

### Automatic logon script (RuTTY patch)

Based on the RuTTY patch, this runs a small script on a session as soon as it connects. The script uses waitfor/halton commands to watch for text from the server and send responses. Logon sequences and repetitive steps then run without typing.

**How to enable:** Configuration > **Session > Scripting**: set a RuTTY script (waitfor/halton style). It runs automatically once connected. To run a script on demand in a live session: system menu > **Tools > Run script file**. Application > KiTTY++ Settings > **Automation** turns the whole engine off for the installation (`scriptmode=no`, in `kitty.ini` with a folder store, else in the registry under `HKCU\Software\kapper.net\KiTTY`). Script files, the login script and the escapes: [docs/SCRIPTING.md](docs/SCRIPTING.md).

**Script file format** (see [docs/examples/logon-script.ksh](docs/examples/logon-script.ksh)):
a script is a plain text file sent line by line. With **Wait for a prompt before
each line** enabled, KiTTY++ waits until the server's output ends with the
**Wait-for text** (e.g. `$`) before sending the next line. It aborts when the
**Halt-on text** appears and gives up after the configured **Timeout**. Lines
starting with the condition character twice (`::` by default) are comments.
With **Use conditions from file** enabled, a line starting with a single `:`
overrides the wait pattern for the following line only:

```
:: logon script: two commands, each after a "$" prompt
uname -a
df -h
:password:
secret123
:: the line above waits for the server's "password:"
```

With **Wait for a prompt before each line** on, a script ends as soon as its
last line is sent. A condition line after the last line keeps a wait for that
prompt. The prompt the last line brings back belongs to the next script: that
script waits for it before its first line, also with **Except for first
command**.

<img src="docs/features/img/config_rutty.jpg" width="585" height="497" alt="Automatic logon script (RuTTY patch)">

### Script bridge

Another program on the same desktop (an AutoHotkey script, a test tool, anything that can send `WM_COPYDATA`) hands a terminal a script to play, as **Tools > Run script file** plays one. The same engine runs it with the session's own settings: delays, wait-for, halt-on, CR/LF. At the level `prompt` the program can also bind itself to the terminal. It then gets one message each time the set pattern ends the host's output. The message holds the matched pattern only, never a byte of the session. This replaces RuTTY's AutoHotkey interface, which classic KiTTY carried and the 0.84 port dropped.

**How to enable:** two switches, both off by default.

- The installation's level: Application > KiTTY++ Settings > **Automation > Script bridge**, `scriptbridge=no|inbound|prompt` (`yes` means `inbound`), in `kitty.ini` with a folder store, else in the registry under `HKCU\Software\kapper.net\KiTTY`. `scriptmode=no` turns the bridge off too.
- The session's arm: **Session > Scripting > Accept script bridge messages for this session**, or **Tools > Accept script bridge** on a running window.

**The key:** every message starts with the script bridge key. This is a separate key, not the broadcast key. The installation's key is on Automation > Script bridge > **Script bridge key of this installation:** (`scriptbridgekey`, derived from the installation's location until one is set. **New key** sets a random one). A session can have its own: **Session > Scripting > Script bridge key:** (`ScriptBridgeKey`).

**The messages** (`dwData` of `WM_COPYDATA`. `<key>` is the script bridge key):

| id | name | direction | data |
|---|---|---|---|
| 5 | `_send` | in | `<key>\0<script>`, at most 64 KiB |
| 6 | `_enable` | in | `<key>\0` then `1` = the window in `wParam` gets `_prompt`, `0` = no more |
| 7 | `_set` | in | `<key>\0<pattern>`: the prompt pattern, in the Wait-for form (`"a" "b"` for several), empty clears it |
| 8 | `_prompt` | out | the pattern that matched. `wParam` is the terminal's window |

`_enable` and `_set` need the level `prompt`. The window bound by `_enable` must run as the same user, at an integrity level no lower than the terminal's. It is checked again before every `_prompt` (same window, same process). A window that does not answer within 1000 ms is unbound. The session continues. Nothing is ever found by window title. Every acceptance and every refusal is a line in the Terminal Window's Event Log, without the script or the pattern.

Not a security boundary: a program running as the same user can type into the session by other means. Like the broadcast, the switches stop accidents and keep the feature off until it is wanted.

Writing such a program, with tested examples in PowerShell and AutoHotkey v2: [docs/SCRIPTING.md](docs/SCRIPTING.md).

### URL hyperlinks

KiTTY++ detects URLs in the terminal output and turns them into clickable hyperlinks. A web address then opens without copy and paste. Settings control whether links are underlined, which modifier key activates them and which browser opens them. This covers links in logs, command output or chat sessions.

Programs that send OSC 8 hyperlinks (e.g. `ls --hyperlink` or Textual and Rich applications) get them clickable too, with the target the program sent. Such a link opens at once only when its text is its target and it is an http, https, ftp or mailto address. Any other link shows its target and needs a confirmation.

**Hovering an OSC 8 hyperlink shows its target. Look-alike links are caught.** The target of an OSC 8 link appears in a tip under the pointer (`HyperlinkPreview`, on). A short web target the tip has shown opens without confirmation. The confirmation shows the host on a line of its own. It marks in red a link text that shows another host and a punycode host. A web address with a host written as a number or encoded is not opened. An address that logs in with a user name before the host gets a red line with the host and the user. The password is shown as `****`. A target whose query carries an address of another owner (a redirect) gets a red line with that host. Links the regex finds follow the same number and user rules. Refused targets stay refused in every confirmation mode.

**OSC 8 `file://` links from the server.** GNU `ls --hyperlink` writes `file://<host>/<path>` for every name it lists. A click on such a link whose host is the session's server downloads the file through Get File: the Save-As opens with the file name filled in. The transfer window then stays open with **Open** and **Open File Location (Folder)**. A click on either closes it. The file goes through Windows' Attachment Services, as a browser download does: the zone mark (Mark of the Web) by Windows' policy and the antivirus scan. **Open** runs through them too, with Windows' own prompts. A block by policy, a failed scan or a removed file is reported in the transfer window. **Open** is then not offered. Programs and scripts (by the last extension, as Windows judges it) get **Open File Location (Folder)** only. Without Attachment Services (Windows XP before SP2) KiTTY++ writes the Internet-zone mark itself. A folder opens in WinSCP, else in FileZilla. With neither installed, the path goes to the clipboard and the folder's listing to the transfer window. The host counts as the server when one of these reports it: OSC 3008 `hostname=`, the first OSC 7 host, OSC 1337 `RemoteHost=`, the first window title `user@host`, the session's Host Name (a short name matches the first label of a full one), a shared DNS address, or `hostname` run once on the server by klink (only over a shared connection or a login without a prompt). Once the shell has moved on to another host, no link is matched. A host that is not matched, or a file missing on the server, shows the link with **Open**, **Copy path** and **Close**. **Open** hands the link to Windows, which sends the Windows login to that host over SMB. **Copy path** copies the decoded path. A path outside ASCII can only be copied for now. Links to this PC open as before.

**Underline hyperlinks** is Always, On hover or Never (`HyperlinkUnderline` 1, 2, 0). On hover underlines the whole link under the pointer, including every piece of an OSC 8 link that shares its `id=`.

**Custom regex** (with **Use the default regular expression** cleared) is checked while typing. While it does not compile, a red line under the field shows the error. A session started with a pattern that does not compile finds links with the default pattern. A notice and a line in the Terminal Window's Event Log report the error.

**How to enable:** Configuration > **Window > Hyperlinks**: **Detect URLs in the output (regex)** (`HyperlinkScan`) and **Allow OSC 8 hyperlinks** (`HyperlinkOSC8`), per session, both on. **Show the target of OSC 8 hyperlinks on hover** (`HyperlinkPreview`). Also **Underline hyperlinks**, whether Ctrl is required to activate links, the browser and an optional hand cursor on hover. **Confirmation before opening a link** (`HyperlinkConfirm`) chooses Always, When the link looks risky (the default) or Only for non-web links. By default, Ctrl+click a URL in the terminal to open it.

<img src="docs/features/img/config_hyperlinks.jpg" width="585" height="497" alt="URL hyperlinks">

---

## SSH and network

### In-terminal (inline) security confirmations

KiTTY++'s SSH security confirmations (an unknown first-seen host key, a changed host key, or a weak/legacy algorithm including key exchange) are dialog boxes by default. The session continues behind them: output, keepalives and a server's close. Each can be shown **inline in the terminal instead**, OpenSSH-style: the details are printed in the session window and the answer is typed, so the prompt never steals window focus. Every choice the dialog offers is available inline too.

- **Unknown host key:** type `yes` to accept and cache the key, or `once` to connect this time without caching it (anything else cancels).
- **Changed host key:** a deliberate two-step confirmation. Type `yes` to accept the new key for *this* connection. KiTTY++ cannot verify the authenticity of a plain SSH host key (it is trusted on first use). Therefore type the exact word `confirmed` to *replace* the stored key for future connections. A reflexive `yes` gets the question again instead of being accepted. `no` or Enter keeps the old key and connects once. `Ctrl-C`/`Ctrl-D` abandons. The heading and security warning are highlighted.
- **Weak algorithm / key exchange:** type `yes` to accept the risk and continue.

During an already-authenticated session (a rekey) the running program owns the terminal, so these prompts cannot be shown inline. KiTTY++ prints the details and abandons the connection instead (reconnect to review). Connection error messages can also be shown in the terminal instead of a box (see `modalerrors`).

**How to enable:** in `kitty.ini [KiTTY]`, set `modalnewhostkeyconfirmation`, `modalchangedhostkeyconfirmation` and/or `modalweakkeyconfirmation` to `no` (default `yes` = classic modal dialog). Each is independent: some prompts can stay modal while others are inline.

### Accept new host keys

Unknown Host-Keys can be stored on first contact without confirmation, as with OpenSSH's `StrictHostKeyChecking=accept-new`: trust on first use, recorded in the Terminal Window's Event Log (klink, kscp and ksftp: on standard error, `Host key stored (accept-new): ...`). A changed key is never accepted this way. The usual changed-key question follows. Under `-batch` the connection ends with exit code 1.

**Only for a server with no stored key.** Host keys are stored per type (ssh-rsa, ssh-ed25519 and others). When the host and port already have a key of another type, the new key requires the usual confirmation, with one more line listing the stored types. Under `-batch` the connection ends with exit code 1. The reason: KiTTY++ requests the key types it knows first, so a changed key of a known type is caught. An attacker posing as the server could offer only a type with no stored key and so skip that comparison. A server that really switched its key type gets the question once.

**How to enable:** per session, Configuration > **Connection > SSH > Host keys** > **Accept new host keys** (`AcceptNewHostKeys`, off by default). For one run, `-accept-new` (kitty.exe, klink, kscp, ksftp). For every session, Configuration > **Application > Security > Host Keys > Settings** > **Accept new host keys in every session** (`[KiTTY] autostoresshkey=yes`). The global setting only switches it on: `autostoresshkey=yes` applies to every session, whatever the session's own setting. With `autostoresshkey=no` (the default) each session's setting decides.

**Jump hosts.** `-hostkey` and `-accept-new` apply to the host itself. The key of an SSH jump host has two separate switches (kitty.exe, klink, kscp, ksftp): `-proxyhostkey <fp>` (may be repeated) pins it. `-proxy-accept-new` stores an unknown one. Both reach the first jump host only. A changed key is always refused. `-J [user@]host[:port]` is the short form of `-proxytype ssh -proxyhost -proxyport -proxyuser` for one jump host. A chain with a comma is refused. `klink -scan -J ...` scans the host behind the jump host and reports its keys only. A refusal on the jump host reads `jump host <host> port <port>: ...`.

### Host key update

After the login an OpenSSH server lists all its host keys (OpenSSH's `UpdateHostKeys`, the `hostkeys-00@openssh.com` extension). KiTTY++ requests a proof of each key the store does not hold: the server signs it for this connection. A proven key of a type with nothing stored is stored. A proven key of a type stored with another value is stored beside it, up to **Keys per type and host**. With `hostkeyspertype=1` it replaces the stored key. A stored key the server no longer offers is removed, together with its time stamps. A failed or missing proof leaves the store unchanged for that connection: only that key's line is written. The key this connection was verified with is never removed. A server list with more keys of one type than `hostkeyspertype` is not used. Its new keys of that type are proven first, then the line gives the reason, so it lists only keys the server proved. Each change is a line in the Terminal Window's Event Log (klink, kscp and ksftp: on standard error too), for example `Host key stored (proven by the server): ...`. kitty.exe also shows a notice for each stored key. A click on it opens the Host Keys leaf filtered to the host. With `updatehostkeys=ask` all changes of a connection need the user's confirmation first, in the form set for **Unknown host key**: lines in the terminal with the answer on a notice, or a box (klink, kscp, ksftp: a question on the console). Without an answer nothing changes. With the Windows Event Log records on (KiTTY++_Session or Application log, see Windows Event Log), each change is also event 213 (kitty.exe, source KiTTY++_kitty) or 313 (klink, kscp, ksftp, source KiTTY++_cli), result stored, added, replaced, made-primary, removed, proof-failed, refused, over-limit, declined or unanswered.

**Only on a verified connection.** The update runs when the server's key matched the stored one, or was stored by this connection (Accept, accept-new). It does not run for Connect Once, for a key from the session's manual host keys, for a certificate, or with `readonly=yes`. A DSA key (its proof is an SHA-1 signature) and a key of a type below the warn line of the session's host-key list are never stored this way. One line in the Terminal Window's Event Log reports each with the reason.

**Why:** a server that later switches its key type is then compared like any known key. Without the update the new type gets the unknown-key question, accept-new included: a key of another type is stored.

**How to set it:** Configuration > **Application > Security > Host Keys > Settings** > **Keys the server proves (hostkeys-00)**: **Store and notify**, **Confirm each change** or **Ignore** (`[KiTTY] updatehostkeys`: `yes`, the default, `ask` or `no`). On the same leaf: **Keys per type and host** (`[KiTTY] hostkeyspertype`, 1 to 32, default 2). Both apply to kitty.exe, klink, kscp and ksftp.

**Rotating a host key on the server.** Generate the new key. Add it as an additional `HostKey` line in `sshd_config` beside the old one. Reload sshd. Clients learn the new key at their next login, proven by the server. Give the clients time to connect, some weeks. Then remove the old `HostKey` line. Clients remove the old key at their next login. The new key may be of the same type as the old one. KiTTY++ stores it beside the old key (**Keys per type and host**, default 2). With `hostkeyspertype=1` the new key must be of a type the server does not offer yet (for example ed25519 beside rsa).

**Retiring a key type.** Remove its `HostKey` line and reload sshd. Clients drop that type at their next login.

A client that does not connect in between gets the changed-key warning once the old key is gone. So does a client with `updatehostkeys=no` or `readonly=yes`.

### Automatic password

KiTTY++ logs in automatically to telnet, SSH-1 and SSH-2 servers with a password stored in the session. For SSH connections the password is supplied during authentication. For telnet it is sent once the connection is up, as if typed. Several lines (for example a login name, a password and a command) can be sent, separated by `\n`. The stored value is tied to the host, so a password cannot be saved in a session with an empty host name.

**How to enable:** Configuration > **Connection > Login > Auto-login password**. It is stored with the session and sent automatically at SSH login. Tick **Show password** beside the field to reveal the stored value. As of 0.84.1.38 the password is **encrypted at rest with Windows DPAPI** (tied to the Windows account), not stored reversibly. Existing/legacy passwords still load and are encrypted again on the next save. NOTE: a one-time security warning still appears when a password is set. DPAPI is machine-bound. It defeats offline/cross-user theft, not same-user malware. It does not move to another PC. For the strongest security, use SSH public-key auth (kageant). In **portable mode** a **master password** can protect it as well, for cross-machine portability. Unlike DPAPI, a forgotten master password cannot be recovered (see *Portable mode*). The master password is required **once per running KiTTY++**. One unlock is shared with the session windows KiTTY++ opens next (from the config box, *New Session*, *Duplicate Session* or the tray launcher), so there is no new prompt for each window. The unlock is handed only to KiTTY++'s own child processes (through an inherited handle, wrapped in memory with Windows CryptProtectMemory). The saved files stay master-password-encrypted at rest.

<img src="docs/features/img/config_password.jpg" width="585" height="497" alt="Automatic password">

### Passwords in memory

Every password of the running session (the auto-login password, the proxy password, a named proxy's password) is kept **encrypted in memory** with Windows `CryptProtectMemory`, scoped to this process. It is decrypted only into a short-lived buffer at the moment of use: at SSH login, when a proxy authenticates, when a password field is shown in the configuration box. The buffer is wiped as soon as the value has been handed over. That covers the resting state (crash dumps, the pagefile, a memory image taken while the window is open), which a wipe on close cannot cover: a crash never runs one. The login script stays encrypted in memory while it waits to run. The key unlocked by the master password and a -masterpwfile passphrase are held protected with Windows' memory protection where Windows offers it.

Two places where the password used to leave the process are covered too. **Duplicate Session** and the tray launcher hand the new window its settings through a shared memory section. The passwords in it are now encrypted for the user's logon. The new window encrypts them again for itself. **Send/Get file** never puts a password on the `kscp`/`ksftp`/`klink` command line, where every process lister and audit log on the machine can read it. A `kscp`, `ksftp` or `klink` of this release gets it **in memory**: a block only that one started process inherits, with the password in it encrypted for the user's logon. Its command line carries `-pwhandle` with a handle number (`-proxypwhandle` for the proxy's or jump host's password). No file is written to disk. The tool takes it once and wipes it. A helper that cannot take a password that way gets no password at all: an installed `kscp` from an earlier release, or PuTTY's own `pscp`/`psftp`, which KiTTY++ falls back to when no `kscp` is present. The transfer window states it. A login by key or through the agent still works. KiTTY++ queries the helper itself instead of guessing from its file name.

The transfer window reports which of those happened, in one line above the tool's output, whenever a password was in play: *Password handover: encrypted, in memory handed to this helper alone*, or *Password not handed over: this helper cannot take it in memory. A current kscp, ksftp or klink of KiTTY++ is needed for that.* A login by key or through the agent hands over no password and prints no such line.

On a Windows too old to encrypt memory (before Vista), passwords are kept as they always were. The session prints one line that reports it, together with anything else Windows cannot do. A password is never refused or dropped because the protection is unavailable. Not covered: a debugger, or code running inside KiTTY++ itself, which can read a password during the moments it is in use.

**How to enable:** always on, nothing to configure.

### Key-file fingerprint pin

A session that authenticates with a private key file can record that file's SHA256 fingerprint. From then on, every connection checks the file against the record **before** offering the key or requesting its passphrase. A file whose fingerprint no longer matches (wrong key path, replaced or tampered with) is refused, with both fingerprints shown in the terminal and in the Terminal Window's Event Log. It is not used at all. The check also protects agent use of the configured key: the agent key to prefer is chosen by matching against the same file. The pin always covers the key itself, never a detached certificate, so certificate renewals from an SSH CA do not affect it. The command-line tools (klink, kscp, ksftp) honour the pin of a loaded session too.

**How to enable:** Configuration > **Connection > SSH > Auth > Credentials** > **Record fingerprint of the key file** (reads only the public half, no passphrase involved), then save the session. Clear the **Pinned key fingerprint** field to switch the check off. Empty = no check (the default).

### Old and weakly protected key files

A login can use a PPK key file (the session's own or a jump host's) in the old version 1 format (no integrity check), or an **encrypted** version 2 file (its passphrase protected by a weak SHA-1 derivation. Version 3, KiTTYgen's default, uses Argon2). Such a file is reported in a notice and in the Terminal Window's Event Log before the connection, once per file per run. The login continues. PuTTY shows a modal box in the middle of the login for version 1 and nothing for version 2. kageant shows the same notice for an encrypted version 2 key loaded at start or added by hand. It writes both warnings into the agent log (`ev="keyfile-warning"`, the path, `warning="old-format"` or `"weak-protection"`). To convert the file, load it into KiTTYgen and save it again.

**How to enable:** always on, nothing to configure.

### Private-key usage confirmation

Keys held in KiTTY++'s key agent (kageant) can require an explicit confirmation for each use. With this enabled, every session that needs the key brings up a pop-up. The use must be approved before authentication proceeds. Unexpected sign-in attempts can then be spotted and refused. A loaded key cannot be used without the user's knowledge. Thanks to [Patrick Cernko](https://people.mpi-klsb.mpg.de/~pcernko/pageant.html) for the original patch.

**How to enable:** For all keys at once, tick **"Require confirmation for every key use"** in the kageant tray menu (persisted, default off). Every signing request then brings up an allow/deny prompt showing the key. Or per key: generate a key whose **comment contains the word `confirmation`** (in kittygen the **Add confirmation** button beside the comment field appends it), then load it into **kageant.exe**. Only that key requires confirmation. Or from **kitty.ini**: `[Agent] askconfirmation=` with the classic three states: `yes` (every use), `auto` (per-key comments only. The default), `no` (never. This also silences the per-key prompts, for automation). A key set to **ask with Windows Hello** in its key details (**Confirm each use:**) gets the Hello check in every mode, `no` included: the global mode is a plain setting any program of the same user can write. kageant finds the ini by itself (`KITTY_INI_FILE`, else next to the exe, else `%APPDATA%`). The ini is the authoritative store when that file sets `[KiTTY] savemode=file` or `dir`, or, with no savemode line, when a portable layout (a `Sessions` folder or `KiTTYState` file) sits beside it. The tray toggle then writes back to it, so a **portable** kageant never touches the registry. The key-list window and the tray tooltip show *kitty.ini mode* when this is in effect. The related **“Notify on key use”** notification (default on) is controlled the same way with `[Agent] messageonkeyusage=yes/no`.

<img src="docs/features/img/config_kittygen.png" width="653" height="590" alt="kittygen with an Ed25519 key loaded">
<img src="docs/features/img/ex_kageant.png" width="732" height="488" alt="kageant key list with a key loaded">


### kageant: Windows OpenSSH agent integration

kageant (KiTTY++'s SSH agent) can act as the agent for the **Windows OpenSSH client** (`ssh.exe`). Keys loaded in kageant are then usable by `ssh`, `scp`, `sftp` and any tool that runs Windows OpenSSH's `ssh.exe`. Git for Windows runs its own copy of `ssh` and needs one setting to use kageant: `git config --global core.sshCommand C:/Windows/System32/OpenSSH/ssh.exe`, or "Use external OpenSSH" in its installer (the kageant manual, Windows OpenSSH section). When enabled, kageant writes `%USERPROFILE%\.ssh\kageant.conf` (an `IdentityAgent` line pointing at its named pipe) and adds a marker-delimited managed block to `%USERPROFILE%\.ssh\config` that includes it. It is **off by default**: kageant never alters the SSH configuration unless enabled. Only its own marker block is touched. The rest of `~/.ssh/config` is preserved byte-for-byte, written atomically with the file's permissions kept and backed up once to `config.kageant.bak`. Tools like `ssh-add` do not use this handler. A future agent release will cover this additional pipe configuration.

**How to enable:** right-click the kageant tray icon → **Register as Windows OpenSSH agent**. Untick to remove the managed block again.

(no screenshot)

### Windows Hello protected keys

A private key can be protected by **Windows Hello** instead of a typed
passphrase. Protection does not encrypt the key again in place. KiTTY++ writes a
*protected copy* whose real passphrase is a long random secret that is never
typed. It puts that secret in a small `.hello` file beside the key, wrapped so
that only the user's Windows account on that machine can unwrap it. Unlocking
is then a face, a fingerprint or the PIN.

Every protected key also has a **recovery door**. KiTTY++ refuses to create
a protected key without one: Hello is bound to this machine and this account,
so a reinstall, a deleted passkey or another PC would otherwise mean the key is
lost. The door is chosen at protect time. A **printed secret** *is*
the key's passphrase and therefore opens the file in any PuTTY-compatible tool.
A **recovery code** works only together with the `.hello` file, so a
printout on its own is not a credential. Keep the chosen door on a medium
other than the machine holding the key. Copy the `.hello` file whenever the
key is copied.

Where it works: **kageant** unlocks protected keys when it loads them (one
gesture covers a whole batch. A short cache covers quick successive
unlocks). **kittygen** generates keys born protected, arms or disarms an
existing key and lists and edits a key's doors. **kittygen-cli** covers scripts:
`--hello` (Windows Hello prompt, as kittygen), `--hello-code`, `--hello-recovery`. **KiTTY++ itself** opens a protected key configured in a
session. It shows a prompt card in front of the terminal that requires it, so with
several windows open it is clear which one wants the authorization. Cancelling
the gesture falls back to a typed prompt that also accepts the recovery
passphrase, the recovery code or the printed secret. **klink, kscp and ksftp**
open a protected key file the same way (`-i` or the session's key file): the
prompt card shows the program and the key file name. Cancelled: the
passphrase prompt on the console, with the same recovery doors.

File transfers started from KiTTY++ work through the **agent**, not the
file. WinSCP and FileZilla know nothing about the sidecar, so KiTTY++ does
not hand them a path they cannot open. Load the key in kageant once and they get it.
If the agent does not hold it yet, the transfer window reports this before the
transfer runs. The FileZilla/WinSCP hand-off brings up a question first.

**How to enable:** in **kageant**, right-click a loaded key → *Protect with
Windows Hello…*. In **kittygen**, tick *Protect with Windows Hello* when
generating, or use *Windows Hello doors…* on an existing key. From
**kitty.ini**: `[Agent] hellocacheseconds=` sets how long one gesture keeps
covering further unlocks (default 60, `0` requires a gesture every time).
**Confirm key use with Windows Hello** on kageant's Settings > Security
(`[Agent] helloconfirm=yes`) demands a Hello gesture for every key-use
confirmation instead of a click. Windows Hello must be set up in Windows. On
a machine without it, protected keys open through their recovery door.
**Group Policy:** the key file policies (category "Key generator") set the
PPK values and can require a passphrase, Windows Hello protection, a recovery
code as the printout, or the Windows Hello entry only. They apply to
kittygen, kittygen-cli and kageant's protect window. See
[docs/GROUP-POLICY.md](docs/GROUP-POLICY.md).

**Over Remote Desktop:** the Windows Hello prompt of a Remote Desktop
session runs at the client PC: the client's face, fingerprint or PIN
(Windows' WebAuthn redirection). No KiTTY++ setting. Client: Remote Desktop
Connection > Local Resources > More > *WebAuthn (Windows Hello or security
keys)* on (`redirectwebauthn:i:1` in the .rdp file). Remote PC: Windows 11
or Windows Server 2022 or later.

**Re-encrypt idle keys** (kageant): a decrypted key returns to its
encrypted state a set time after it was decrypted or last signed, whichever
is later. The next use requires the passphrase and the clock restarts. The encrypted copy stays in memory, so
no file is read again and the key stays listed. Settings, Security page: the
mode (*Off*, *Keys without their own timeout*, or *All keys*: per-key
values ignored, for a site whose rules demand it) and the
time. A key's own time lives in its key details. From **kitty.ini**:
`[Agent] autoencryptmode=off|default|enforce` and `autoencryptseconds=` (seconds,
`10m`, `2h`, `1d`, or `use` / `immediately` for right after each signature. 30 s to 7 d). In kageant both time fields are combo boxes listing these values. Any other time can be typed.

### kageant: forwarding to other SSH agents

kageant forwards key requests to other SSH agents on the same PC: KeePass with KeeAgent, gpg-agent, Bitwarden, the Windows OpenSSH agent or another program's Pageant window. 8 targets at most. Programs see one agent: kageant's keys first, then the keys of each target. A signature or a removal for a key kageant does not hold goes to the first target that lists the key, after kageant's confirmation and destination rules. A target is served only while a KiTTY++ program or a program on the trusted list with the role `agent` holds its pipe or window. The Key List shows the forwarded keys with the program holding them (column **Held by**). The agent log records each use and confirmation of a forwarded key (event IDs 165, 166) and a refused or silent target (164). The setup for each agent and the programs that cannot be targets: [docs/AGENT-FORWARDING.md](docs/AGENT-FORWARDING.md). KeePassXC is no agent: it adds its keys to kageant, see [docs/AGENT-INTEROP.md](docs/AGENT-INTEROP.md).

**How to enable:** kageant **Settings > Forwarding**, **Add pipe...** or **Add window**. From **kitty.ini**: `[Agent] forwardtarget1=\\.\pipe\openssh-ssh-agent`. Windows Vista and later.

(no screenshot)

### kageant: load keys on startup

kageant can remember the loaded keys and add them again automatically at the next login, **encrypted/deferred** (the passphrase is requested only the first time a key is actually used). After a passphrase-protected SSH-2 key is first used, kageant returns the long-lived in-memory key state to a private blob protected with Windows `CryptProtectMemory`. It unprotects and deserializes it only temporarily for signing. Normally added SSH-2 keys use the same protected steady state. kageant tracks the file paths of loaded keys automatically. Enabling the option also installs an autostart entry, so kageant starts at login without a hand-made Startup shortcut. Only key-file *paths* are stored, never passphrases or key material.

In a **portable** install (kitty.ini authoritative, see the confirmation section) the list lives in kitty.ini instead of the registry, so it travels with the stick. Keys inside the install folder are stored as paths relative to it (they survive a drive-letter change). A key added from elsewhere brings up a choice: copy it into the portable folder, or reference it where it is (machine-local). The autostart itself is machine-local either way. A portable kageant places a **login shortcut in the user's Startup folder** (registry-free). An installed/registry-mode kageant uses the classic `HKCU\…\Run` entry. Both are pinned to the current machine and path and do not follow the stick. This suits a fixed or unattended install. Disabling the option removes them. The agent is single-instance: if another kageant/pageant is already set to autostart from a different location, enabling this shows a warning (only one agent runs at a time. The other entry is not touched). If a remembered key cannot be found at startup (e.g. the stick is on another machine), kageant shows a single tray notice and skips the key. The key stays on the list. The tray launcher has the same one-click **Start at login** toggle (a Startup-folder shortcut) in its menu.

A key that was not there at startup stays on the list and is loaded when its file appears: when a drive is plugged in, when a key that was unloaded with its media comes back, or on **Retry unavailable keys** in the key-list window, beside *Show unavailable keys*. The button helps for a file that came back over the network, or a stick that was already in when kageant started. It is greyed out when no key is waiting. Either way the key is checked against the fingerprint kageant recorded for that path. The check is made on the key the agent actually ends up holding, not on a separate look at the file beforehand. A key that is **not** the remembered one is refused, not kept. The key list shows its State as *mismatch* (the details of that key explain what happened). A tray notice reports it. No question comes up during login or while a device is plugged in. If the user replaced the key on purpose, open that row in the key list and use **Accept this key**. It shows the recorded fingerprint against the one the file holds now and only then remembers the new one. A key with no fingerprint on record (remembered by a version before 0.84.1.74) is not loaded, at its own path or on another drive letter. It shows as *unverified* with a notice. **Accept this key** loads it and records its fingerprint.

Keys that come back on a drive can sign again at once, so one notification reports them: "kageant: keys available again", with the count and the drive. A click opens the key list. The agent log records each key with its fingerprint, comment, file and trigger (event ID 117). **Settings > Agent > Notify when startup keys become available** (on by default, `[Agent] messageonkeyarrival`) silences the notification only.

**How to enable:** right-click the kageant tray icon → **Load remembered keys at startup**.

(no screenshot)

### kageant: reorder loaded keys

kageant offers its loaded keys to a server in list order. The server tries them in turn. The order therefore matters with several keys: offering the wrong ones first can hit a server's "too many authentication failures" limit before the right key is reached. The key-list window has **Move Up** / **Move Down** buttons to set that offer order, e.g. to put the most-used key first. The chosen order is saved by key fingerprint and restored on the next start, also when *Load remembered keys at startup* is enabled. Reordering works whether a key is still encrypted/deferred, already protected in memory, or temporarily unprotected for a signing operation.

To make a session use one key only, set that key's file in the session's **Connection > SSH > Auth > Credentials** box **Private key file for authentication**: its `.ppk`, or a `.pub` file with only the public key. With the agent running, KiTTY++ then requests only that key from the agent and ignores the others.

**How to enable:** in the kageant key-list window, select a key and use the **Move Up** / **Move Down** buttons.

(no screenshot)

### kageant: lock the agent

The tray menu's **Lock agent** keeps the keys loaded but neither offers nor uses them until **Unlock agent**. Settings > Security, **Action when Windows is locked**: **No action** (the default), **Lock the agent**, or **Re-encrypt the keys**. A disconnected remote desktop counts as locked. Re-encrypted keys that have a key file require their passphrase when Windows unlocks, the others on first use.

`ssh-add -x` / `-X` lock and unlock kageant when Settings > Security **Allow client programs to lock the agent (ssh-add -x / -X)** is ticked (off by default). A notification shows the program that locked. The tray's Unlock agent clears its lock. After each wrong passphrase the next unlock is refused for 0.1 s per wrong passphrase so far, at most 10 s. After the tenth wrong passphrase, programs can no longer unlock the agent, not even with the right passphrase, until Unlock agent in the tray menu. The keys stay loaded. The lock does not survive a restart of kageant.

**How to enable:** right-click the kageant tray icon → **Lock agent**. Settings > Security for the rest. From **kitty.ini**: `[Agent] lockwithwindows=keep|lock|reencrypt` and `allowipclock=yes`.

**Changes through agent forwarding.** A program on a server the agent is forwarded to may list the keys and log in with them. By default it cannot add a key, remove one, or lock or unlock the agent: **Settings > Security > Block changes through agent forwarding (add, remove, lock)**, `[Agent] blockforwardedchanges=yes` (the default). A refused request is recorded with reason `forwarded`. kageant detects a forwarded agent by the binding its forwarding client sends (session-bind marked for forwarding: KiTTY++'s kitty.exe and klink, OpenSSH's ssh from 8.9). A client without it is not recognised.

**Programs built on PuTTY before 0.75.** They reach the agent through window messages (WM_COPYDATA) instead of the named pipe. kageant does not identify the program that sends such a request: any program can hand the request's file mapping to another program and pose as it. **Allow requests by window messages (PuTTY before 0.75)** on **Settings > Security** (`[Agent] allowwmcopydata`) is a legacy option and off by default. Such a request counts as coming from an unknown program: it never gets a key unlocked for another program. A notification appears once per run. A click on it opens that page. KiTTY++'s own programs use window messages only when the named pipe cannot be opened.

**The Windows OpenSSH agent pipe.** *Serve the Windows OpenSSH agent pipe* on kageant's **Settings > Agent** (`[Agent] opensshpipe`, off by default) makes kageant serve `\\.\pipe\openssh-ssh-agent` beside its own pipe. Windows' ssh.exe and ssh-add then reach kageant with nothing else set. KeePassXC with "Use OpenSSH" hands its keys to kageant over that pipe, as a known program under kageant's normal rules. When another program holds the pipe (the Windows service OpenSSH Authentication Agent, Bitwarden, gpg-agent), a notice shows it and kageant serves its own pipe only. A click on that notice, or **Windows OpenSSH service...** under the checkbox, opens the service box: the service's state, then **Run as administrator** to stop it (and to disable it when kageant starts at login) or to turn it back on with its former start type. **Copy commands** puts the commands on the clipboard for a PowerShell started as administrator. The agent log records it (`agent-pipe`, event ID 162).

**Another program holds the Pageant window.** A window-only agent (Pageant before 0.75, KeePass with KeeAgent) holds the window of the window messages without a pipe. kageant starts beside it on its own pipe and creates no window of its own. A notice shows the program and its path. Programs that use window messages reach that program, not kageant. On Windows XP kageant does not start beside it (exit code 3): XP cannot read which program serves a pipe, so the agent check judges the window's owner there. The agent log records both cases (event ID 161).

**Leaving the Pageant window to another program.** KeePass with KeeAgent looks for the Pageant window once, when KeePass loads the plugin. If kageant holds it, KeeAgent serves no keys. **Settings > Security > Leave the Pageant window to another program (KeeAgent, gpg-agent)** (`[Agent] leavepageantwindow`, off by default, also a Group Policy) makes kageant create no window, so KeePass can start before or after kageant. Programs that use window messages (PuTTY before 0.75) then reach that program, not kageant. kageant's agent log does not record them. **Allow requests by window messages** is greyed out while it is on. It applies at once. Turned on, kageant closes its window (restart KeePass afterwards). Turned off, kageant creates the window again, unless another program holds it by then. No notice about another program's window appears while it is on. Windows Vista and later.

(no screenshot)

### kageant: destination of a key use

klink, kscp, ksftp and kitty.exe bind their agent connection to the server they connect to (`session-bind@openssh.com`). An OpenSSH client from 8.9 on (the Windows `ssh.exe` included) does the same. After the key exchange the client sends the server's host key, the session id and the server's signature over that id. kageant verifies the signature and keeps the binding for the connection. On a bound connection the key-use confirmation shows **Destination:** (the host name and the SHA256 fingerprint of the server's host key) and one **Forwarded via:** line per agent forwarding hop. The agent log writes `dest=` and `fwd=` on every signature, confirmation and refused request of a bound connection. Each binding is a separate record: `ev="session-bind" result="accepted"`, `dest=`, `forwarding="yes"` or `"no"`. In the Windows Event Log (KiTTY++_Agent or Application log, source KiTTY++_agent) it is event ID 102.

The fingerprint is the verified part. The host names come from the KiTTY++ host-key store or, while kageant reads it, from OpenSSH's `%USERPROFILE%\.ssh\known_hosts` (plain entries: a hashed entry holds no name). A name from `known_hosts` is marked `(known_hosts)`. The names are shown for orientation only. klink, kscp, ksftp and kitty.exe also send the host name they connected to, right after the binding (`session-bind-host-v00@kapper.net`). That name comes first, marked `(client)`. It is the client's claim, never verified and never used for a decision. kageant takes it only as a host name (RFC 1123) or an IPv4 or IPv6 address, so a look-alike or right-to-left character cannot make the confirmation or the Windows Hello prompt read as another server. kitty.exe and klink send only such a name. The port sent with it is used for one decision only: a port condition of an **All servers of a host CA** destination. The host names found by the lookup follow when they differ from it, at most 5 names in all, then `+N`. Example: `SHA256:WCvM... monitor.example.net (client) 192.0.2.21 +1`. An OpenSSH client sends no name: the lookup's names stand alone. Without a name the fingerprint stands alone.

A binding whose signature does not verify is refused and logged as a refused request with the reason. The login continues. A binding signed with SHA-1 (`ssh-rsa` from an RSA host key, every `ssh-dss` signature) is refused the same way: the login continues without a destination, so a key restricted to destinations is not used on it. An identical repeat of a binding is answered with success and adds nothing, as in OpenSSH's agent. A binding sent by window messages (WM_COPYDATA) is refused: every such request reaches the agent as the same client. A KiTTY++ login holds one agent connection: the binding first, then the key list and every signature. With agent forwarding, kitty.exe and klink bind each forwarded agent connection for forwarding (`forwarding="yes"`) before they relay it. A jump host's login binds a separate connection to the jump host. The Terminal Window's Event Log shows the outcome ("Agent connection bound to host key ..." or "Agent connection not bound" with the reason). An agent without session-bind (PuTTY's Pageant, an older kageant) answers with a failure. The login then continues unbound. A key without destination rules behaves as before. A connection without a binding (PuTTY, older KiTTY++ versions, OpenSSH clients before 8.9) gets the confirmation as before.

**Keys restricted to destinations.** A key can be restricted to the servers it may log in to: OpenSSH's `ssh-add -h` (restrict-destination-v00@openssh.com), or kageant's own rule editor, **Key details > Restrict...**. The editor is a tree. It shows each key with rules and its destinations below it (host, optional user, optional via host for use through a forwarded agent, forwarding allowed to the key's other destinations). The host keys of each destination are looked up in the KiTTY++ host-key store, the CA store and, while kageant reads it, known_hosts. They are shown before OK. kageant then signs a login with the key only on a connection bound to one of those servers, with OpenSSH's checks. On a connection bound elsewhere the key is not even listed. A connection without a binding gets no signature from it. The rules follow the key by fingerprint and survive a restart (one DPAPI-encrypted file, `kageant-rules.dat`). A re-add with `-h` replaces them. A plain re-add keeps them. A refusal is event 104 with the reason. A rule file that cannot be read refuses every key instead of lifting the rules. **Add destination** offers two kinds: **Server or pattern** and **All servers of a host CA** (a CA of the KiTTY++ CA store, no host name, no host key in the rule). In the rule editor a host name may be a pattern (`*.customer.com`, `*` also across dots) with one of two choices. **Fixed list: host keys known now** (the default) is a snapshot of the keys stored under matching names. **Checked at each login: any matching host** matches the names stored for the server's host key at each login: a new server works after its first host key prompt. The editor warns that a program running as the same Windows user that writes the host-key store, or known_hosts while kageant reads it, can widen the rule. The former choice **Host CA only** is gone. A rule file that still holds it loads, but the destination matches no server. The editor refuses OK until it is changed or removed. Every rule shows its origin in the tree and in Key details: "Set by <program path>, <date time> (host keys looked up by that program)" for `ssh-add -h`, "Set in the rule editor", or "Origin not recorded" for a rule from an older rule file. While kageant reads known_hosts, a program's rule also shows "host keys as in known_hosts" or "host keys not in known_hosts: N of M". The editor accepts a pattern only with a fixed domain of two labels or more at its end (`*.customer.com`, not `*.com` or `customer.*`). `ssh-add -h` stays as in OpenSSH. On a connection bound for a login, kageant lists the keys whose rules match the server by its host keys first, then those matched by a pattern, then the unrestricted keys, each group in the offer order. Key details lists the destinations, one per line, with the count on the first line. The key list draws a restricted key's row in the theme's info colour. On a bound login, klink, kscp, ksftp and kitty.exe query kageant for the number of keys it held back (`withheld-keys-v00@kapper.net`). When that is not 0, they show "kageant: 1 key restricted to other servers was not offered." before the next authentication method, in the terminal and in the Terminal Window's Event Log. kageant gives that count only to a connection bound for a login, never through a forwarded agent. When the key list a program receives is empty because the rules left out every key kageant holds, kageant shows a notice once per agent connection: the program, the server and the reason, for example "ssh.exe got no key for web01." and "Every key kageant holds is restricted to other servers." It follows **Notify when a key is used**. The agent log records it as event 104 with result `no-key-offered`. kageant serves PuTTY's `list-extended`, `reencrypt` and `reencrypt-all` to its own window only: a remote host behind a forwarded agent cannot re-encrypt the user's keys. Programs read a key's state with `key-state-v00@kapper.net` (kitty.exe's reconnect wait does). The wire format of the kapper.net extensions: [docs/PROTOCOL-AGENT-KAPPER.md](docs/PROTOCOL-AGENT-KAPPER.md).

**kageant's command line as ssh-add.** `kageant -h web01 -h "jump01>deploy@web02" key.ppk` restricts the key files of the call to those destinations. The values are those of OpenSSH's `ssh-add -h`: a host also as `host:port`, the last host also a pattern (`*.customer.com`, a fixed list of the host keys known now). kageant looks up the host keys itself, as the rule editor does. A host without a host key adds no key and ends with exit code 1. A running kageant receives the keys with the destinations as `ssh-add -h` sends them, with kageant.exe as the rule's origin. `kageant -d key.ppk` or `-d SHA256:...` removes a key from the running kageant, `-D` every key, under its policy as for any program. The reports go to the command prompt. `-h` no longer opens the help: `-help` does. For each key the command line adds, kageant reports the destination rules the rule file holds for it. `kageant -l` lists every key of kageant and of its rule file with its rules and their origins (the rule file alone when no kageant runs). `kageant -R key.ppk` removes every rule of a key, loaded or not, after a confirmation at the desktop (Windows Hello with **Confirmations require Windows Hello**). The two reach the running kageant as `rules-list-v00@kapper.net` and `rules-remove-v00@kapper.net`, refused through a forwarded agent. `rules-list-v00` is answered only to a process that runs from kageant's own program file. A key's rules stay in the rule file when the key is removed. The notices of an add and a removal show the rules that apply or stay (not for the startup keys at kageant's start). The rule editor keeps a port typed with a host (`web01:2222`) and records every key whose rules its OK changed (event 116, the rules in `restrict`).

**All servers of a host CA.** A host CA signs the host keys of a fleet. The server sends its certificate in the key exchange. The client side holds only the CA's public key, in the KiTTY++ CA store: configuration box **Application > Security > Certificate Authorities**, or `kitty.exe -host-ca`. Creating the CA and signing host keys with their names: [docs/SSH-CERTIFICATES.md](docs/SSH-CERTIFICATES.md). Example: **Key details > Restrict... > Add destination > All servers of a host CA**, pick the CA under **CA:**, OK. At each login kageant reads that CA from the CA store (its key and its **Valid hosts**). It signs a login to a server with a certificate from that CA, valid now, with a name **Valid hosts** admits. A port condition in **Valid hosts** is checked against the port the client sends after its session-bind (`session-bind-host-v00@kapper.net`: KiTTY++'s kitty.exe, klink, kscp, ksftp). kageant cannot verify that port. For a client that sends none (OpenSSH's ssh.exe), a port condition is never met, negated or not (`*.example.com && port:22` admits nothing, `*.example.com || port:22` every name in `example.com`). **Ignore the port for clients that send none** under the CA (shown while **Valid hosts** has a port condition) drops the port conditions for such a client: `*.example.com && port:22` then admits every name in `example.com`. An expression of port conditions only admits nothing. A plain host key, another CA, an expired certificate, a name **Valid hosts** does not admit, or a certificate without names gets no signature. Key details and the tree show `CA: <name> (Valid hosts: <expr>)`, followed by `, port ignored for clients that send none` when that box is ticked. The editor warns that a program running as this Windows user that edits the CA store can widen the rule. With `ssh-add -h`, OpenSSH treats the certificate's name as the pattern and the rule's name as the text: `ssh-add -h "*.example.com"` does not cover `web.example.com`. List each server instead (`-h web.example.com -h srv01.example.com`). kageant checks `ssh-add -h` rules with PuTTY's certificate check: exact comparison of the names. A certificate without names is valid for no host (OpenSSH 10.3 and later). The kinds: **All servers of a host CA** for a CA fleet, **Fixed list: host keys known now** for known servers, **Checked at each login: any matching host** for customer servers without a CA (with its warning).

**A key's certificates.** A key and each OpenSSH certificate of it are separate entries in the agent (`ssh-add` adds both when the certificate file lies beside the key), but they sign with the same private key. Destination rules and **Confirm each use** belong to the private key: a certificate signs only where the key may, with the strictest confirmation set on any of them. The key list shows the key and its certificates as one row. Its **Certificate** column reads "certificate" or "2 certificates" while every one is valid, amber "expires in 3 days" for one that expires within 14 days, red "EXPIRED since <date>" or "valid from <date>" for one servers refuse. The most urgent comes first, with "(+1)" for the others. Remove, Move up, Move down and dragging act on the key and every certificate of it. Key details lists each certificate: the CA's fingerprint, the principals, the validity, its status and its critical options. With several certificates, each starts with "Certificate N of M". Its **Fingerprints:** show SHA-256 and MD5, plus the forms including the certificate only where they differ. kageant checks the certificates shortly after keys are added or removed, once a day and after a resume from sleep. A certificate that expires within 14 days gets an amber notice. One that is expired or not valid yet gets a red notice that stays until clicked. Each notice appears once per run and is recorded in the agent log as event 141 (`ev="certificate"`). The rule editor's panel of a key with a certificate notes that the rules apply to the key and every certificate of it.

**OpenSSH's known_hosts, on opt-in.** kageant reads `%USERPROFILE%\.ssh\known_hosts` only while **Settings > Agent > Read the OpenSSH known_hosts file** is ticked (`[Agent] readknownhosts=yes`, default off). Off, kageant never opens the file. On, it gives host names for `dest=` / `fwd=` and the confirmation (marked `(known_hosts)`), keys for **Look up host keys** (plain, hashed and `@cert-authority` entries, source `known_hosts`) and names for **Checked at each login** destinations. A key on a `@revoked` line is never taken, for any host (agent log event 142). A signature permitted only through such a name carries `reason="known_hosts"` in the agent log. KiTTY++ never writes the file.

**How to enable:** always on, nothing to configure. OpenSSH's known_hosts as a source: **Settings > Agent > Read the OpenSSH known_hosts file**.

(no screenshot)

### kageant: FIDO security keys

kageant holds security keys made with `ssh-keygen -t ed25519-sk` or
`-t ecdsa-sk`, also NIST p384 security keys
(`sk-ecdsa-sha2-nistp384@openssh.com`, for a server with an OpenSSH after
10.6p2, the current release). `ssh-add id_ed25519_sk` adds one, with its
certificate if there is one. The key list shows it as *Ed25519 security
key*, *NIST p256 security key* or *NIST p384 security key*. The secret stays on the
device. For each signature kageant sends the request to the device through
Windows' security-key support (webauthn.dll, Windows 10 1903 or later).
Windows shows its prompt for the touch. A key made with
`-O verify-required` also requires the PIN. No kageant confirmation box
comes before it, whatever the confirmation
setting: the touch is the confirmation. A missing device, a cancelled
prompt or no touch within 60 seconds ends the request with the reason in
the agent's log. On older Windows kageant refuses to add such a key.
kitty.exe, klink, kscp and ksftp also sign with a security key file on
their own, without kageant: the session's **Private key file for
authentication**, or `-i` for the command-line tools.
Details: [docs/FIDO-KEYS.md](docs/FIDO-KEYS.md).
kageant also reads the key file itself: Add Key, its command line and the
startup keys take it, so the key is back after a restart. kageant prompts for
a passphrase on the file as for any key file.

**Over Remote Desktop:** kageant, kittygen and kittygen-cli in a Remote
Desktop session use the security key plugged into the client PC. Windows
forwards each request (WebAuthn redirection): the touch and the PIN happen at
the client. No KiTTY++ setting. Client: Remote Desktop Connection > Local
Resources > More > *WebAuthn (Windows Hello or security keys)* on
(`redirectwebauthn:i:1` in the .rdp file). Remote PC: Windows 11 or Windows
Server 2022 or later.

kittygen creates such a key on the device: Parameters > **FIDO**, the type
(Ed25519, NIST p256 or NIST p384) and **PIN required (verify-required)**, then
Generate. Windows prompts for the touch and the PIN. Save private key
writes a PPK, which kageant loads like any key file. Conversions > Export
OpenSSH key writes the file for `ssh-add` and OpenSSH. The file holds no
secret: a passphrase only keeps a copy of the file from being used with the
device. On the command line: `kittygen-cli -t ed25519-sk` (or `ecdsa-sk`,
`ecdsa384-sk`),
`--verify-required` for the PIN.

**[Full how-to →](docs/FIDO-KEYS.md)**: creating the key, the server side,
kageant, ssh-add, the same key on another PC, what the failures mean.

### Dark mode

KiTTY++'s windows follow a colour theme. It covers the terminal window's title bar, border and scroll bar (its client area keeps the session's own colours). It also covers the configuration box with its dialogs and every kittygen window. In kageant it covers the key list, key details, the agent log and its record view, settings, About and the modal message boxes. It also covers the kscp transfer window, the host key dialog and the popup menus of every program: right-click, Alt+Space, the launcher's and kageant's tray menus, kittygen's menus. The choices are **Follow the system** (the default: it tracks the Windows app-colour setting and changes with it while a window is open), **Always light** and **Always dark**. On Windows 11 the title bar is painted in the window's own colour instead of the system's, so it reads as part of the window, not as a band on top of it.

It is **one setting for the whole suite**, not one per program. A change in any program applies to all of them **at once, in every open window**: configuration windows, Manage Sessions, the launcher, kageant, kittygen and open terminals (frame and menus), also those running as administrator. A portable copy and an installed one keep the setting in different places, so a change in one leaves the other as it is.

It only paints the WINDOWS elements. A terminal's own colours are a per-session setting and are left alone. A dark KiTTY++ still opens each session in the colours set in the session's settings.

It needs **Windows 10 1809 or newer**. Windows never gave Win32 dialogs a supported dark mode, so a few controls are drawn by hand. See [KNOWN-ISSUES.md](KNOWN-ISSUES.md).

The same change moved kageant's windows to **Segoe UI 9**, the Windows system font since Vista. It replaces the 8pt shell font, which maps to Tahoma and stopped being the system font in 2006. The settings dialog became four tabbed pages (*Agent*, *Security*, *Removable media*, *Log*) and reopens on the last page shown. One consequence: remembered column widths in the key list and the agent log are pixel counts measured against the old font. They reset once. The columns then size themselves to the new font.

**How to enable:** in **Application > KiTTY++ Settings > Appearance**, or in the kageant key-list window, **Settings…** → *Agent* tab → **Colour theme**. From **kitty.ini**: `[KiTTY] theme=system`, `light` or `dark`.

(no screenshot)

### Post-quantum key-exchange warning

On every SSH connection, KiTTY++ checks whether the negotiated key-exchange algorithm is one of the post-quantum hybrid algorithms (mlkem768x25519-sha256, mlkem768nistp256-sha256, mlkem1024nistp384-sha384, sntrup761x25519-sha512 and its older name sntrup761x25519-sha512@openssh.com). If the server supports none of these (common on older or unpatched servers), the key exchange falls back to a classical algorithm. KiTTY++ then prints the warning of OpenSSH 10.1 and later at connection time. It shows that the session is not protected against "store now, decrypt later" attacks:

```
** WARNING: connection is not using a post-quantum key
exchange algorithm.
** This session may be vulnerable to "store now, decrypt
later" attacks.
** The server may need to be upgraded. See
https://openssh.com/pq.html
```

(Each `**` line is one line in the terminal. They are wrapped here.)

The terminal window shows it with a red "WARNING:". klink, kscp and ksftp write it to standard error, without colour codes. The Terminal Window's Event Log holds one line with the algorithm's name. A rekey that falls back from a post-quantum key exchange to a classical one writes OpenSSH's one line to the Terminal Window's Event Log only (a notable line: the badge on the terminal points to it), never to the terminal. The complete rules, the differences from OpenSSH and the Terrapin warning: the manual, Kex panel, "Post-quantum key exchange warning" and "Strict key exchange and the Terrapin warning". On by default.

**How to enable:** On by default. To turn it off: **Connection > SSH > Kex > Warn if Key Exchange is not post-quantum secure** (uncheck). The three-line warning appears once per session, after the first key exchange.

(no screenshot)

### Command-line key generator (kittygen-cli)

`kittygen-cli.exe` is a console-mode SSH key generator that brings the full `puttygen` CLI to Windows. The existing `kittygen.exe` is a GUI tool only. `kittygen-cli` generates, converts and inspects keys from a script, a CI pipeline or any Windows console without a GUI window.

Supported operations:

| What | Example |
|---|---|
| Generate Ed25519 key | `kittygen-cli -t ed25519 --new-passphrase NUL -o mykey.ppk` |
| Generate RSA 3072 key | `kittygen-cli -t rsa -b 3072 --new-passphrase NUL -o mykey.ppk` |
| Export PPK → OpenSSH | `kittygen-cli mykey.ppk -O private-openssh -o mykey` |
| Export OpenSSH → PPK | `kittygen-cli mykey -O private -o mykey.ppk` |
| Show fingerprint | `kittygen-cli -l mykey.ppk` |
| Show public key | `kittygen-cli -O public-openssh mykey.ppk` |
| Change passphrase | `kittygen-cli mykey.ppk -P --new-passphrase newpass.txt -o mykey.ppk` |

All key types, output formats and Argon2 KDF options of upstream PuTTY are available. Run `kittygen-cli --help` for the complete list.

`kittygen-cli.exe` is included in the installer and the release ZIP alongside `kittygen.exe`. It has no Start-menu shortcut (it is a command-line tool. Add its folder to `PATH` for convenience).

(no screenshot)

### SSH certificates (user and host)

Instead of copying every public key into `authorized_keys` on every server, a **certification authority** signs the user's key once. Each server is configured to trust that CA, with an expiry date and a list of principals attached. The same idea works in the other direction. A server whose host key carries a certificate is trusted from the first connection, so "the host key is not cached" no longer appears on every new or rebuilt machine. KiTTY++ supports both halves.

A host certificate **without names** (signed without `ssh-keygen -n`) is valid for no host, as in OpenSSH 10.3 and later: a CA can issue one by accident. A stolen one would let one server pose as any host. Such a server gets the host key prompt. The Terminal Window's Event Log has the reason. Sign host keys with their names. The exception per CA, **Accept certificates without names (any host in Valid hosts)** in the CA's record, is off by default and not recommended: it reopens that gap. kittygen's **Certificate info...**, `kittygen-cli -O cert-info` and **Add certificate to key** warn about a certificate without names. Details: [docs/SSH-CERTIFICATES.md](docs/SSH-CERTIFICATES.md).

**How to enable:** for the user's own key, **kittygen** > `Key` > **Add certificate to key** (the certificate is then carried inside the `.ppk`). Or keep it as a separate file and point Configuration > **Connection > SSH > Auth > Credentials** > *"Certificate to use with the private key (optional)"* at it. The separate file is easier with short-lived certificates: a renewal is then a file drop with no key handling. From a script, `kittygen-cli --certificate <file>` does the same. `kittygen-cli -O cert-info` prints what a certificate asserts. To trust a CA that signs **host** keys, use Configuration > **Application > Security > Certificate Authorities** (the *Configure host CAs* button on a session's Host keys panel opens it. Stored per user and portable-mode friendly). The keys themselves are listed on **Application > Security > Host Keys**: host, type and bits, SHA256 fingerprint, first seen and last written. The list sorts by any column, narrows by **Filter:** (host, port, type or fingerprint) and follows changes to the store while it is open. The selected key's full details are shown underneath, with **Copy**, **Delete** and **Verify**. **Verify** queries each host for its current key in the background (through `klink`, no login involved) and marks a **MISMATCH** in red. On a session's **Connection > SSH > Host keys** panel, **Scan/Edit** queries the host for every key type it has. It can **Accept** a new key (a changed one only after a second question showing both fingerprints), **Delete stored** keys of that host, or **Pin** the presented fingerprints into the session's manual host keys. The same from a shell: `klink -scan [-t type,..] host[:port]` and `klink -knownhosts [host[:port]]`, with `-json` for scripts. On the command line, `-i <key.ppk> -cert <certificate>` works for `kitty.exe`, `klink.exe`, `kscp.exe` and `ksftp.exe`.

**[Full how-to, including the OpenSSH server side →](https://github.com/hknet/KiTTY/blob/kitty-0.85/docs/SSH-CERTIFICATES.md)**: certifying a key step by step, `TrustedUserCAKeys` / `AuthorizedPrincipalsFile`, host certificates, a throwaway local lab to try it all safely and what the common failures mean.

(no screenshot)

### Port knocking

Port knocking hides a server's SSH port behind a secret sequence of connection attempts. The real service stays closed to anyone who does not know the pattern. KiTTY++ sends this knock sequence automatically just before it opens the actual connection. This reaches servers that are otherwise locked down against attacks from the internet. The sequence is a comma-separated list. KiTTY++ performs the knocks on every connect.

**How to enable:** Configuration > **Connection** panel, *Port knocking sequence*: the knocks sent before the real connection is opened. The knocks take the connection's route: every address of the host without a proxy, otherwise through the session's proxy or SSH jump host. kscp, ksftp and klink knock the same way (`-knock`). Each knock and each failure is a line in the Terminal Window's Event Log.

The list is `port:protocol` entries (`tcp`, the default, or `udp`) separated by commas, spaces or semicolons, with `N:s` for a pause of up to 60 seconds: `2001:tcp, 1:s, 2002:udp`. A pause runs on a timer, so the window keeps working. Without a proxy every address of the host is knocked, IPv4 and IPv6. Through a proxy or an SSH jump host each TCP knock is a connection to the host's port through it. The proxy's answer decides whether the knock counts as sent. A UDP knock cannot go through a proxy: such a sequence is not sent. The session connects without knocks. An invalid entry (a range such as `2001-2005` included) or more than 64 entries stops the connection before the first knock. kitty.exe shows the reason in the terminal. kscp, ksftp and klink end with exit code 1. A failed or unanswered knock through a proxy and a sequence not sent because of a UDP knock show in the terminal too.

(no screenshot)

### Remote command as an SSH subsystem

The **Remote command** box (Connection > SSH) can start a server-side SSH **subsystem** instead of an ordinary command line. This is the mechanism SFTP uses internally, available for any subsystem a server offers, such as one declared with `Subsystem` in `sshd_config`. Tick **The command names a subsystem** below the box to send the command that way. The command still runs without a pty unless one is requested as well (Connection > SSH > TTY). klink has the equivalent command-line switch `-s`, which can be combined with `-t` for a pty.

**How to enable:** Configuration > **Connection > SSH**, tick **The command names a subsystem** below the Remote command box, or run klink with `-s` (add `-t` for a pty).

(no screenshot)

### Reconnect by failure condition

A failed reconnect attempt is classified by how far it got. Each condition has its own action. The design goal: auto-reconnect never feeds fail2ban (hknet/KiTTY#66). Each decision is in the Terminal Window's Event Log with the error text.

| Condition | Default | Why |
|---|---|---|
| Name does not resolve | keep retrying | the server never sees it |
| No TCP connection (refused, timeout, unreachable) | keep retrying | sshd logs nothing |
| Closed before login (banner, key exchange) | retry 3 times | sshd logs `[preauth]` |
| Agent key locked | wait for unlock | no server contact. Agent checked locally every 5 s, one attempt once usable |
| Login prompt not answered (or cancelled) | stop | nobody at the keyboard |
| No agent, no key (no agent key, no key or certificate file, no GSSAPI on offer) | stop | nothing to log in with |
| Closed during login | retry once | PAM/LDAP timeout, sshd restart |
| Login refused | stop | retrying = fail2ban |
| Not recognised | retry once | the Terminal Window's Event Log requests a report |

Retries back off: *Wait between reconnect attempts*, times *Backoff factor* per retry (1 = fixed, default 2, up to 10), up to *Max retry timer* (default 300 s). This caps the wait, not the attempts: `retry` continues until a login succeeds or the window is closed. Every row offers every action. The defaults are the recommendation. A login resets all counts. A session that was logged in and drops still reconnects at once.

**How to enable:** Application > KiTTY++ Settings > **Reconnect & Prompts**, group Reconnect, *When reconnecting fails* (kitty.ini `[KiTTY]` `reconnectmaxdelay`, `reconnectbackoff`, `reconnectdns` … `reconnectother`: `retry` / `3` / `1` / `stop` / `wait`). Per session: Connection > *Retries after a failed login*: `never` stops the login rows (closed before/during login, refused, not recognised) for that server.

(no screenshot)

### Proxy choice

Proxy choice serves hosts reached through a bastion, a jump server or a corporate HTTP/SOCKS proxy: the same proxy is not set up by hand for every session. Proxies are defined once as reusable **named proxies**. Two controls use them. The **Proxy override options** dropdown in the Session panel amends the *next connection only* and never writes anything into the session. **Load into this window** on the Connection/Proxy panel adopts a preset into the settings being edited, so a Save keeps it. The caption of the dropdown changes to **PROXY OVERRIDE ACTIVE** in bold red whenever the choice would make the connection differ from the stored session, including *No proxy* for a session that has one. Typical uses: a SOCKS proxy kept open on a bastion (for example via a dynamic port forward), or a route through a company HTTP proxy, without entering it on the Connection/Proxy panel every time.

Named proxies are managed in a built-in editor. An **Edit** button sits next to the dropdown and on the Connection/Proxy panel. The editor creates, edits and deletes definitions with the full set of proxy settings: type, host, port, username/password, the command for Telnet/Local types, excluded hosts, DNS-at-proxy and diagnostics. Each proxy's password is **encrypted at rest** exactly like a session password (Windows DPAPI in the registry, or the master password in portable mode). It is decrypted only when a session that uses the proxy actually connects.

A named proxy can also be an **SSH jump host**. With one of the *SSH jump host* types in the editor, KiTTY++ opens a real SSH connection to that host and tunnels the session through it (the equivalent of OpenSSH's `ProxyJump`). The three variants differ in *how* the tunnel is made on the jump host:

- **SSH jump host (port forwarding):** the normal choice. After logging in to the jump host, KiTTY++ requests a standard forwarded connection from its SSH server to the destination (a `direct-tcpip` channel, like `ssh -J` / `plink -nc`). Nothing is executed on the jump host, so it works even for restricted accounts with no shell. The server must allow port forwarding.
- **SSH jump host (execute a command):** for jump hosts where port forwarding is disabled but programs can run. KiTTY++ logs in, runs the command from the *Command* field on the jump host and uses that command's input/output as the tunnel. `%host` and `%port` in the command are replaced by the real destination, e.g. `nc %host %port` or `socat - TCP:%host:%port`.
- **SSH jump host (invoke a subsystem):** like *execute a command*, but starts a named SSH **subsystem** (the *Command* field holds the subsystem name) instead of a shell command. Only useful when the jump host's sshd is configured with a dedicated forwarding subsystem. Without such a subsystem, use one of the other types.

**An empty proxy password is normal for an SSH jump host.** The jump connection then authenticates like any other SSH session: keys loaded in **kageant** are tried automatically, then a private key file. Only if none of that works is a password requested at connect time. The jump host's host key is checked and cached like any other host's. On first contact the usual new-key question appears and the key goes into the host-key cache. From then on it is verified silently. A changed key is refused. What pins it in advance depends on how the jump host is defined. The **target** session's *manual host keys* apply to the destination only. A jump host given as a **saved session** brings that session's own manual host keys (and its key file and agent settings). A jump host given as a plain **hostname** has no pins and relies on the cache. A run without a window for the question (klink, kscp, ksftp, a hidden start) aborts an unknown jump host instead of accepting it. (For the non-SSH types an empty password behaves differently: an HTTP or SOCKS5 proxy requests credentials only *after* it has rejected the anonymous attempt.)

**Where the jump host's settings come from.** Unlike OpenSSH's `ProxyJump`, the jump connection does *not* inherit the target session's settings. KiTTY++ loads a separate configuration for it. Which one depends on how the proxy was defined:

- **A named proxy states what its Name indicates:** the *.. this is ..* setting in the editor, beside the Name/IP field. *A hostname or IP-address* uses **Default Settings** with the proxy's own host, port, username and password applied on top. *Possibly the name of a saved session* keeps PuTTY's rule: a Host matching a saved session loads that entire session as the jump configuration. A proxy that states neither follows `[KiTTY] namedproxy=` in kitty.ini. Its default is `sessionorhostname` (PuTTY's behaviour). The alternative is `hostname`. The choice exists because the old rule is invisible when it applies. A jump host that shares its name with a saved session brings that session's own proxy along, so an SSH jump can silently run through an unrelated HTTP proxy. The Terminal Window's Event Log records which reading was used on every connection.
- **A host typed by hand on the Connection/Proxy panel** keeps the upstream PuTTY behaviour. If it matches the name of a **saved session**, that whole session is used: its private-key file, username, port, agent setting and its own proxy. Otherwise it is a bare hostname and Default Settings apply.

Either way, agent authentication to the jump host follows the *Attempt authentication using kageant* checkbox (Connection → SSH → Auth) of *that* configuration, not of the target session. If the jump host needs a specific private key instead of an agent key, save a session for it and type that session's name as the proxy host by hand.

**Multiple jump hops.** There is no comma-separated jump list. Chain sessions instead. A hand-typed proxy host that matches a saved session inherits *that* session's proxy too. To reach `A → B → C`, give session C a proxy whose host is the saved session B, whose own proxy points at A. The chain is **bounded at 5 hops**, so a chain that loops back on itself fails with an error stating the limit instead of hanging. Change the limit with `[KiTTY] proxychainmax=` in kitty.ini. Each link is written to the Terminal Window's Event Log as `proxy chain link N: host port`.

<img src="docs/features/img/config_proxyeditor.png" width="585" height="468" alt="Named proxy editor">

**How to enable:** The dropdown appears automatically once any named proxy is defined. To add one, click **Edit** beside it (it opens the editor on the selected definition) or the button on the Connection/Proxy panel. Pick it from the Session panel to override the next connection only, or use **Load into this window** on the Connection/Proxy panel to make it part of the session. The latter requires a confirmation first that lists everything it replaces (including the username and password). It shows a red warning when the session has *Save settings on exit* enabled, because the change would then persist without an explicit Save. To force the dropdown always on or off, set `[ConfigBox]` `proxyselection=yes` (or `no`) in kitty.ini. The default is `auto`.

<img src="docs/features/img/config_proxychoice.jpg" width="585" height="497" alt="Proxy choice">

### Workplace proxy mode

Sometimes the proxy is not a property of any session but of the current location. At a customer site, on a VPN or in a hotel, *everything* has to go through one local proxy. Editing every session for that (and undoing it later) is the wrong tool.

Workplace proxy mode is that switch. Pick a named proxy and the time it stays on. Until it is switched off, **every** connection KiTTY++ makes goes through it: from the configuration box, the launcher, a desktop shortcut, an `ssh://` link or an auto-reconnect, whatever each session stores. **No session is modified**, so there is nothing to undo afterwards.

**Switching it on and off.** *Application → Workplace Proxy* is the switch's own settings page. It is separate from the Proxy panel because it is not a setting of the current session. Choose the proxy, choose *Switch off after* (1, 2, 4, 8 or 12 hours, or only when the launcher exits) and press **Switch on**. The launcher's tray menu does the same in one click, with the last chosen proxy and duration. Either place can switch it off again.

**How it ends.** The session launcher holds the mode. It ends when the user switches it off, when the time runs out, or when the launcher stops: logging off, shutting down or killing it all end the mode. Nothing is left behind for the next day. A launcher that KiTTY++ started only to hold the mode closes again when the mode ends, unless `[Launcher] exitwithworkplace=no` is set. A launcher started by the user always stays.

**Seeing it.** A window whose connection really went through the proxy shows a dark green frame and `⇄ workplace proxy` in its title, for as long as that connection lives. This describes the *connection*, not the mode. A window that was already open when the mode was switched on does not go through the proxy and shows nothing. A window that does keeps showing it even after the mode ends: an established connection cannot be re-routed. The launcher's tooltip shows the proxy and the time left. A notice near the clock reports when the mode goes on, off or times out, once each, never on every start. Only the timeout notice offers to switch it back on. After a manual switch-off, KiTTY++ treats the switch-off as intended.

**When the proxy stops answering** (usually because the user has left the place it belongs to), the failed connection offers to open *Application → Workplace Proxy*. There the mode can be switched off or pointed at another proxy. Nothing is switched off automatically.

**How to enable:** define at least one named proxy (above), then *Application → Workplace Proxy* → **Switch on**, or the launcher's tray menu. The duration notice can be lengthened with `[Launcher] proxynoticeseconds=` in kitty.ini.

<img src="docs/features/img/config_workplace.jpg" width="585" height="497" alt="Workplace proxy mode">

### SSH handler (URL/OS integration)

KiTTY++ can register itself with Windows as the program that opens **ssh://**, **telnet://** and **kitty://** links. Once registered, a click on such a link in a browser, a mail client or any other application starts KiTTY++ and connects. Clickable connection links on intranet pages or in documentation then start a session with a single click.

`ssh://[user@]host[:port]` connects to a host. A trailing path is ignored, so a link copied from anywhere still works. `kitty://<session name>` opens a saved session. Both forms work on the command line too, registered or not: `kitty.exe ssh://server.example.com` is a valid way to start KiTTY++. A password given inside a URL (`ssh://user:password@host`) logs in like a password given with `-pw` and is overwritten in the command line once read, so a task list shows `ssh://user:****@host`. That shortens its exposure to the moment of the start. A log of process starts and the browser's history still hold it.

**A link can open a saved session** (`urlsessions=yes`, *Application → KiTTY++ Settings → System → Session Integration* → **Open links with: A matching saved session**). A session matches when its Host Name (or its own name, the folder ignored) equals the link's host, its protocol is the link's (`ssh://` SSH, `telnet://` Telnet), its port equals the link's (22 / 23 when the link has none) and it stores the link's user or none. A session saved with another user never matches. One match opens with all its settings. Several matches bring up a list to choose from. Cancel opens nothing. No match opens on Default Settings as before. The link's user and password apply to the session found for that connection only. A link with only the host logs in with the session's stored user and password, which go only to the host and port they were saved for. Nothing is written to the store.

A `kitty://` link identifies a session the way `-load` does. It can carry the folder path, with `/` as the separator: `kitty://Linux/web/srv01` opens `Linux\web\srv01`. A bare name such as `kitty://srv01` opens the session of exactly that name at the top level, or else the one session of that name in any folder. A link therefore keeps working after the session moves into a folder. A name that exists in more than one folder opens nothing and shows the matching paths. Links are percent-decoded: a session name containing `%` is written `%25` in a link, a space `%20`.

**How to enable:** run **`kitty.exe -sshhandler`**. As administrator it registers for all users on the machine. Run normally it registers for the current account. The machine-wide installation requests the rights itself. A protocol another program already opens is **reported and left alone**. Add `-force` to take it over. The report then shows the `reg` command that restores the old setting, which is exported first.

Registering also adds KiTTY++ to Windows' Default apps. If another program claims `ssh://` there, choose KiTTY++ under Settings > Default apps: Windows lets only the user make that choice. With `-yes` (an unattended run from a script or installer), the programs that claim the links are listed without opening Settings.

| Option | Effect |
|---|---|
| `-force` | also take over protocols another program opens (the previous setting is exported first) |
| `-user` | register for the current account, without requesting administrator rights |
| `-yes` | skip the question a portable KiTTY++ brings up before writing to the registry |
| `-puttyurl` | also register **putty://**, classic KiTTY's name for `kitty://` (read either way) |
| `-uninstall` | remove the handlers again (only those that point at a KiTTY) |

A **portable** KiTTY++ brings up a question before writing anything: a registration outlives the copy that made it and then points at a program that is no longer there.

(no screenshot)

---

### Applications: the programs that travel with the install, checked

**Application > Security > Applications** lists the KiTTY++ program files beside the running program and shows for each whether it checks out. Two checks exist. A file is judged by the checks it carries. The release stamp is a signed hash inside the file, verified with the release's public key compiled into this build. The signing key is destroyed when the release is made. The Authenticode signature is verified by Windows against the publisher. The rule is the one the programs already apply when they start each other: whatever this KiTTY++ carries, every file beside it must carry too. A red row is a file that was changed, is signed by someone else, lacks a check this build has, or is another version. A grey row is a file nothing here could judge. Programs in the folder that are not KiTTY++'s are counted and listed, not judged. A click on a row gives the path, size, version, signer, hash and the reason. Copy puts the table on the clipboard. Every red row also goes to the Windows Event Log (Application log, source KiTTY++) as event 905.

**How to enable:** always on. The panel runs the checks when it opens.

(no screenshot)

### Warning when an unverified agent serves the keys

An SSH agent holds the user's private keys and signs with them on request. Any program can offer to be that agent: it is a named pipe. The first program there answers. A program in that position sees every key request KiTTY++ makes.

A signed KiTTY++ checks which program answers before its first request leaves, on the named pipe and through the old Pageant window alike. It checks again whenever another program answers later, also for the requests a server sends through agent forwarding. It shows a warning when the agent is not a signed build it recognises. It also shows a warning when it cannot check that program at all. klink, kscp and ksftp make the same check and write the warning to standard error. Windows XP cannot verify the SHA-256 signature: there the integrity stamp of the release decides. The owner of the Pageant window stands for the pipe's server there. The warning does not claim that the agent is malicious. A self-built kageant, or another agent of the user's choice, is unverified too. KiTTY++ shows *which program* it is about to hand a signing request to, at the moment it matters.

Turn the warning off when an agent that cannot be verified is used deliberately. Otherwise leave it on.

**How to enable:** **Application > Security**, *"Warn when an unverified agent serves the keys"*. Stored per installation (`[KiTTY] verifyagent` in `kitty.ini`), not per session.

(no screenshot)

### Busy agent pipe: a set wait, never window messages

When every instance of the SSH agent's pipe is taken, a terminal window, klink, kscp and ksftp wait up to a set time for one to come free (default 5 seconds, 0 to 60). Then the agent request fails with the line "SSH agent pipe busy: no answer within N s", in the Terminal Window's Event Log (the window shows it) and on standard error of the console tools. A request to an agent with a pipe never falls back to window messages: kageant refuses those by default. Window messages are used only where no pipe exists at all (Pageant before 0.75).

**Agent pipes only.** With *"Agent over window messages (Pageant before 0.75)"* (`[KiTTY] agentwmcopydata`, on by default, also a Group Policy) switched off, the terminal, klink, kscp and ksftp use agent pipes only. A program that holds only the "Pageant" window then counts as no agent. When such a window is there, the Terminal Window's Event Log and the `-v` output of klink, kscp and ksftp show one line. kageant's forwarding to other agents is not affected.

**Refuse weak algorithms.** With *Algorithms below "warn below here":* (`[KiTTY] weakcrypto`, `prompt` by default, also a Group Policy) set to *Refuse*, the terminal, klink, kscp and ksftp end a connection instead of prompting when it would use an algorithm below the "warn below here" entry of the session's Kex, Host keys or Cipher list, or when it is open to the Terrapin attack. The Terminal Window's Event Log and standard error of the console tools show the reason (`Refused: ... (weakcrypto=refuse)`). The lists are per session, so this setting is how an administrator keeps users from accepting weak algorithms.

**How to enable:** **Application > Security**, group *SSH key authentication*, *"Busy agent pipe: wait up to, in seconds (0 = no wait)"*. Stored per installation (`[KiTTY] agentpipewait` in `kitty.ini`). The Group Policy "Busy agent pipe: maximum wait (seconds)" sets it for every user.

(no screenshot)

### Trusted agents: foreign SSH agents an administrator accepts

**Application > Security > Trusted Agents** lists the foreign agents (Bitwarden, KeeAgent, gpg-agent, stock Pageant) that the terminal, klink, kscp and ksftp accept without the warning above. An entry is the signer and the issuing CA of the program's Authenticode signature plus the `OriginalFilename` of its version resource. The signature covers that resource: a renamed copy of another program of the same signer does not match. An unsigned program is entered by its SHA-256 (each update needs a new entry). The registry value of an entry carries the program's path as its name (`agent: C:\Program Files\GnuPG\bin\gpg-agent.exe`). The list shows the file name. The line under it shows the path and the full hash of the selected entry. The panel shows the agent that serves now. *Trust this agent...* adds it. *Remove...* takes the selected entries out (one Windows prompt).

The list is stored where only an administrator writes: `HKLM\Software\kapper.net\KiTTY++\TrustedAgents` and the same subkey of the Group Policy key under HKLM or HKCU. Both buttons need administrator rights. The elevated copy reads the program itself and shows the entry before it stores it. The user's own store is never read for the list: any program the user runs could write there. A trusted agent writes the information record 228 (328 for the console tools) to the Windows Event Log instead of the warning.

**How to enable:** **Application > Security > Trusted Agents**, *"Trust this agent..."* (administrator rights), or the Group Policy list *"Trusted agents and pipe clients"* (`docs/GROUP-POLICY.md`).

(no screenshot)

### kageant pipe clients: KiTTY++ programs and trusted programs only

By default kageant serves every program of the user on its pipes. **kageant > Settings > Clients**, *"Pipe clients"*, narrows that to KiTTY++'s own programs (by their signature, or the integrity stamp of a 32-bit release) and the trusted list's entries with the role `client`. Every other program is refused on every pipe kageant serves (its own, the Windows OpenSSH agent pipe, the additional named pipe) before its first request. This includes a program whose file kageant cannot read. The page lists the programs refused since kageant started. *"Trust..."* gives the selected one an entry with the role `client`. The first refusal of a program writes agent log record 163 and shows a notice that opens the page. Requests by window messages keep their own setting.

The setting (`pipeclients`) and the list live in the machine key `HKLM\Software\kapper.net\KiTTY++` or a policy key. Both buttons need administrator rights. The elevated kageant shows a confirmation first. kageant reads them at every new connection, without a restart. Every program without an entry stops working in this mode: Windows' `ssh.exe` and `ssh-add`, git, WinSCP, FileZilla, scripts, the WSL relay. Windows' own OpenSSH binaries carry no signature of their own. Their entry is the SHA-256. A Windows update of OpenSSH needs a new one. Windows XP does not report the program of a pipe client: there the setting is not offered and kageant serves every program.

**How to enable:** **kageant > Settings > Clients**, *"Change..."* (administrator rights), or the Group Policy *"Serve only KiTTY++ programs and trusted programs"* (`pipeclients` = `trusted`) with the list *"Trusted agents and pipe clients"* (`docs/GROUP-POLICY.md`).

(no screenshot)

## Technical features

### Automatic command

KiTTY++ sends a command to the server automatically as soon as a Telnet or SSH connection is established. The same startup command is then not typed at every login. Several commands are separated by the two characters `\n`. Special sequences pace the input: `\p` waits one second (repeat it for longer pauses), `\s05` pauses for five seconds (any value works) and `\\` sends a literal backslash.

Three `kitty.ini` `[KiTTY]` settings fine-tune the timing. **initdelay**: seconds before the first automatic send after the connection opens (default 2.0). **commanddelay**: seconds between two lines of the command script (default 0.05 = 50 ms). **bcdelay**: milliseconds between each *character*, default 0 = off. `bcdelay` helps when a host drops characters that arrive too fast (serial consoles, slow embedded devices). Set e.g. `bcdelay=3`. It paces every automatic keyboard send: autocommand, login scripts, user commands and the send-text boxes. The text is typed from a timer in steps. The pauses and the character delay are timer intervals, so the window keeps working while a long text is typed.

**How to enable:** Configuration > **Connection > Login > Auto-command**: a command sent to the server automatically right after login. The delay before the first send is `initdelay` (seconds, default 2.0) in the kitty.ini `[KiTTY]` section. Raise it for hosts that are slow to present their prompt. The delay between subsequent lines is `commanddelay`.

<img src="docs/features/img/config_autocommand.jpg" width="585" height="497" alt="Automatic command">

### Force CR/LF on the Enter key

By default, Enter sends a single carriage return to the remote host. Some servers and devices expect a full CR+LF line ending to recognise the end of a line. This option forces that behaviour.

**How to enable:** Tick **Terminal > 'Enter key sends CR LF'** (session key `EnterSendsCrLf`). When on, Enter sends CR+LF instead of CR only, for servers that need both.

**Shift+Enter sends LF.** **Terminal > Keyboard > 'Shift+Enter sends LF'** (session key `ShiftEnterSendsLF`, default off): Shift+Enter sends LF (as Ctrl+J) in place of CR while no program has a keyboard protocol on. Programs such as Claude Code read LF as a new line in the input. With the kitty keyboard protocol or xterm modifyOtherKeys on, Shift+Enter is sent in the protocol's encoding. Enter, Ctrl+Enter, Alt+Enter and the keypad Enter are unchanged.

<img src="docs/features/img/config_forcecrlf.jpg" width="585" height="497" alt="Force CR/LF on the Enter key">

### Run a locally saved script on a remote session

KiTTY++ replays a script file stored on the local PC into the connected remote session. The lines from the file are sent to the remote machine as if typed. This automates repetitive command sequences: setup routines, repeated diagnostics or any series of commands often run on a server.

**How to enable:** Use the scripting menu / Session > Scripting to play a locally stored script line-by-line into the active remote session.

(no screenshot)

### Session logging with timestamps

KiTTY++ writes a session's output to a log file and can stamp every logged line with the time it was written. With timestamps, a log can be correlated with a ticket, a monitoring alert or another machine's log.

The stamp is a **strftime** pattern that sets the layout: `%Y-%m-%d %H:%M:%S ` gives `2026-08-12 15:31:55 ` and `%d.%m.%Y %H:%M:%S: ` gives `12.08.2026 15:31:55: `. In addition to the standard strftime codes, **`%f`** inserts milliseconds. **An empty field writes no timestamps.** Logs then look exactly as before.

The **log file name** takes its own substitutions. They keep one file per host or per day instead of overwriting a single file: **`&H`** host name, **`&P`** port, **`&Y` `&M` `&D`** year/month/day, **`&T`** time as HHMMSS and `&&` for a literal `&`. So `kitty_&H_&Y&M&D.log` becomes `kitty_server1_20260812.log`. Characters that are illegal in a Windows file name are replaced automatically, so an IPv6 address in `&H` cannot produce an unusable name.

The default name is `%APPDATA%\KiTTY++\logs\&H\&Y-&M-&D.log`: a folder per host, a file per day. Where the settings travel with the program (a folder store, `savemode=file`, the portable build) it is `%KITTYPP_DIR%\logs\&H\&Y-&M-&D.log`, beside the program. **Missing folders of the path are created** when the log opens (the Terminal Window's Event Log records the first one created), so a per-host folder like `&H` works from the first connection. A `%VAR%` the machine does not have creates nothing. The error then shows the path with the variable's name.

Timestamps apply to the session logs: *Printable output* and *All session output*. The SSH packet and raw-data logs are deliberately left alone. They already timestamp every record in their own format, which other tools parse.

The button under the field fills in a sensible pattern. Pressing it again clears the field. Its label always shows which of the two it will do.

**Rotation.** A new log file starts when the log file name changes, at most every N seconds (*New log file at most every*). A name with `&T` gets a new file every N seconds. A name with a date only, as `kitty_&H_&Y&M&D.log`, switches within a minute after midnight. A name without date or time switches rotation off, with one line in the Terminal Window's Event Log: reopening the same name would overwrite the log.

**Deleting old logs.** A time-varying name leaves a new file behind every day or every rotation. Two settings under the rotation row trim them per session, the way journald trims its journal. *Delete logs after N days* removes this session's logs last written more than N days ago. *Keep logsize below N MB* removes the oldest until their total is under the cap (`0` = off for both). Only files the log name could have produced are touched: the date and time codes become digits, `&H` and `&P` any text, so `kitty_&H_&Y&M&D.log` looks for `kitty_*_????????.log`. Only the log's own folder is searched, never a subfolder. A name with no `&Y` `&M` `&D` `&T` in it deletes nothing. Neither the log being written nor a file another program has open is ever removed. The cleanup runs before the log opens and after it closes, never on a timer. Deletion is permanent. Each run that deleted anything is event 901 (count, size, rule, pattern) in the Windows Event Log (Application log, source KiTTY++). While the session is open, a line with the same counts goes to the Terminal Window's Event Log. `&H` matches any host: two sessions logging to the same folder under the same name pattern share one retention budget.

**Reading the log during the session.** The window menu's **Tools** section opens the log this session is writing, in the program Windows uses for `.log` files. No search for the file is needed. It works with a rotating name, where the current file changes through the day. Next to it is an item that either clears the log or starts a new one. Its label shows which. With a fixed file name it can only empty the file. With a time-varying name it starts a new file and keeps the old one.

Both can be given keys in `kitty.ini`, which helps when logs are checked often:

```ini
[Shortcuts]
; open this session's log file
openlogfile={CONTROL}{SHIFT}L
; show the Terminal Window's Event Log
eventlog={CONTROL}{SHIFT}E
```

**A log file that already exists, with nobody at the desktop** (a service, a scheduled task that runs whether a user is logged on or not): the session logs nothing instead of waiting on a question nobody sees. Event 907 with the log file goes to the Windows Event Log (Application log, source KiTTY++). Session > Logging > "What to do if the log file already exists", `-logoverwrite` or `-logappend` set the choice beforehand.

**How to enable:** **Session > Logging**. Choose what to log, set *Log file name*, then put the pattern in *Timestamp (strftime format)*, or press the button beneath it. For rotation, set *New log file at most every* and put a date or time code in the file name.

(no screenshot)

### Windows Event Log

Sessions (kitty.exe), the console tools (klink, kscp, ksftp), kittygen, kittygen-cli and the agent kageant can write their actions to the Windows Event Log: session opened and closed, host key, login and each refused login attempt (jump hosts and proxies included), the proxy a connection went through, every transferred file, every generated or saved key and every change to the agent's keys. There is one event ID per kind of record. Every field is a separate insertion string. The records can be filtered in Event Viewer and forwarded with Windows Event Forwarding. Each record carries the Windows account that wrote it. With the system MSI the records go to the logs `KiTTY++_Session` and `KiTTY++_Agent`. Without it, they go to the Application log. KiTTY++ sends no syslog itself.

Setup, the logs, read access and forwarding: [docs/WINDOWS-EVENT-LOG.md](docs/WINDOWS-EVENT-LOG.md). Every event ID with its fields: [docs/EVENT-IDS.md](docs/EVENT-IDS.md).

**kageant's agent log is a signed chain.** Every line of the agent log file carries `seq`, `prev` (the SHA-256 of the line before it) and `sig`, an Ed25519 signature with a key kageant makes at its start and holds in memory only. A changed, deleted, swapped or added line breaks the chain. Anchor records (event ID 171) put the run's public key and the chain head into the Windows Event Log with every destination, the file alone included. Every agent event ends with `seq`, `sig`, `ts` and `prev`, so each one can be checked from the Windows Event Log alone. `kageant -verifylog <file>` or **Verify** in the agent log window checks the file, its rotated generations and the events against the anchors (exit code 0 intact, 1 broken, 2 cannot verify). `-anchors <file.evtx>` reads the anchors from an exported log. A record that repeats the one before it is counted, not written again: one record (event ID 172) holds the count.

**How to enable:** **Application > Security**, group **Windows Event Log**: *kitty.exe sessions*, *klink, kscp, ksftp*, *kittygen* (`[KiTTY] sessioneventlog`, `clieventlog`, `kittygeneventlog`, off by default). **KiTTY++ Event Viewer** there opens Event Viewer on the suite's records. kageant: **Settings > Log > Destination** (`[Agent] agentlogsink=file|eventlog|both`. With the system MSI installed the default is both).

(no screenshot)

### Standard output to the clipboard

KiTTY++ can route a session's terminal output straight into the Windows clipboard. The clipboard acts as a printer: the result of a remote command can be pasted directly into another Windows application, with no manual selecting or copying. Typical uses: a directory listing, a config file or any command output reused locally.

**How to enable:** Pick **'Windows clipboard'** as the printer in **Terminal > printing** (or tick *Print to clipboard*). Then send terminal output to the clipboard with the ANSI printer-controller sequence: `printf '\e[5i'; cat file; printf '\e[4i'`.

<img src="docs/features/img/StdoutToClipboard.png" width="585" height="432" alt="Remote-controlled printing to the Windows clipboard">

### Restricted process ACL (-restrict-acl)

Inherited from PuTTY: starting KiTTY++ with the `-restrict-acl` command-line option locks down the Windows process ACL. Other programs running under the same user account then cannot open the KiTTY++ process (for example to read its memory, which holds session passwords while connected). Every window KiTTY++ spawns from such a process inherits the restriction: sessions started from the configuration box, duplicates, "open new with current settings". `kageant` and `kittygen` accept the option too. Trade-offs: the lockdown also blocks legitimate same-user tooling such as screen readers and other accessibility or automation software. During an in-place MSI upgrade the Windows Restart Manager cannot inspect restricted windows. The installer then reports *"a critical application holds files in use"*, offers no close-and-restart handling and closes the windows. Up to and including 0.84.1.60, sessions spawned from the configuration box ran with this restriction unintentionally, always, regardless of options. Since 0.84.1.61 it applies only when requested.

**How to enable:** off by default. There are two ways to turn it on.

Per shortcut, add `-restrict-acl` to the command line, typically in the shortcut target: `"C:\Program Files\KiTTY\kitty.exe" -restrict-acl` (with the launcher: `kitty.exe -restrict-acl -launcher`).

**How to verify that it is on.** A failure to *apply* the ACL is loud: KiTTY++ reports it and exits instead of running unprotected. A setting that is never read is silent, though. `kitty.ini` has several candidate locations. A user could therefore believe the process was hardened when it was not. A restricted process now shows its state in the usual places:

- the **window title** carries `(RESTRICTED)`, beside `(PROTECTED)`, `(ONTOP)` and `(BROADCAST)` (needs `wintitle=yes`, the default)
- the **configuration box** title carries it too, which is visible when KiTTY++ starts without a session
- the **About box** of both KiTTY++ and `kageant` states it in words
- the **tray tooltips** of `kageant` and of the launcher show `(RESTRICTED)`.

All of them report the process's real state, not the setting, so a `-restrict-acl` shortcut, an inherited restriction and `restrictacl=yes` all show identically. It means "this process's ACL is locked down", nothing wider. `kittygen` never shows it, because it does not read the `kitty.ini` key.

Globally, tick **Application > Security > Hardening > Restrict access to KiTTY++ processes (restrictacl)**, or put `restrictacl=yes` in the `[KiTTY]` section of `kitty.ini`. That applies the restriction to every KiTTY++ process that reads the file, without editing each shortcut target. It is applied early in startup, before the command-line switch would be. **`kageant` honours the same key**, so the process that actually holds the loaded private keys is covered by the one setting. It applies the ACL at the top of its startup, before any key is loaded. `kittygen` does not read it: pass it `-restrict-acl` to harden it. `yes` is the only value with an effect. A process cannot lift its own restriction, so `restrictacl=no` does not lift a restriction that `-restrict-acl` or a parent window already applied. If the ACL cannot be applied, KiTTY++ reports the error and exits instead of running unprotected: the same fail-closed behaviour as the switch.

Unlike most `[KiTTY]` settings, `restrictacl` is never read from the user's registry: a leftover value there would silently cancel the `restrictacl=yes` written in the file. Precedence: a mandatory Group Policy, then the machine lock (**Lock for all users...** next to the check box, `HKLM\Software\kapper.net\KiTTY++`, for all users of the computer), then `kitty.ini`, then a recommended policy. The policy and the machine lock are described in [docs/GROUP-POLICY.md](docs/GROUP-POLICY.md#the-machine-lock-for-restrictacl).

Enabling it globally also applies the upgrade trade-off above to every window: an in-place MSI upgrade closes the sessions without reopening them, because the Restart Manager cannot inspect a restricted process.

(no screenshot)

---

### Send text to every window (broadcast)

One KiTTY++ can type into the others. `kitty.exe -sendcmd "uptime"` sends that text
to every KiTTY++ window that is listening. `/command uptime` in the commands
console does the same from inside a session. This helps when the same line has to go
to a dozen open machines.

The text is **typed into the session, exactly as if typed by the user**. It is not
run as an internal KiTTY++ command: `-sendcmd "/delreg"` puts those characters in
front of the remote shell. It does not delete anything locally.

Any program running under the user's account could send the same message.
A broadcast therefore has to pass four gates before a window accepts it. Every
refusal is written to that Terminal Window's Event Log with the reason:

1. **The sender identifies its group.** Messages in the pre-0.85 format, which
   carried no sender identity, are refused.
2. **The installation allows it.** `[KiTTY] sendcmdmode=yes` in kitty.ini,
   **off by default**: nothing arrives anywhere until it is turned on.
3. **The broadcast key matches.** Each installation derives its own key, so a
   portable copy on a stick and an installed one cannot type into each other by
   accident. Set a custom key with `[KiTTY] sendcmdgroup=<text>`, or per session.
4. **The session accepts broadcasts.** Off per session. Ticked in
   **Session > Broadcast**, or from the terminal's **Tools > Accept broadcast**
   for the current window.

**Session > Broadcast** also shows the key this session listens for, with
**Copy** (the key is long and meant to be carried to another session)
and **Clear** (back to the installation's own key). A line under the field shows
the origin of the key: generated for this installation, taken from kitty.ini, or set
for this session.

**Aiming a broadcast.** `-sendcmdkey <key>` sends to the sessions carrying that
key instead of the installation's. With the same key on a group of sessions, one
command reaches exactly those and nothing else:

    kitty.exe -sendcmdkey lab-row-3 -sendcmd "systemctl restart nginx"

**Several commands at once.** `-sendcmdfile <file>` sends every line of a text
file as one command each, in order, with the auto-command pause between them
(an empty line is a bare Return). `-sendcmdkey` applies to it too.

**A hung window does not stop the rest.** Each window gets up to two seconds
to take the line. One that does not answer is skipped. The next window still
gets the line. The sender's Event Log records the skipped window with its
process id. `-sendcmd` and `-sendcmdfile` then end with exit code 2.

**Keys go into the terminal itself.** `\kXX` keys with a modifier, Escape,
Home and End are translated by the receiving terminal and go straight into
its input. `\c` sends the break to the server. No key goes through Windows'
keyboard, so the window need not have the focus and no other window can
receive a key. The modifiers reset at the end of each send. The Win key is
not sent. The login script, the shortcuts and the input boxes use the same
path.

**The Broadcast leaf.** **KiTTY++ Settings > Automation > Broadcast** holds the
installation's side of the feature: the master switch, the **group key of this
installation** as an editable field (empty = derived from the install location
of this copy. Type a key to join or split installations. **Clear** derives it again),
and a **send console**. The console lists the saved sessions that accept broadcasts, or the open
terminals that accept right now, grouped by key. Pick the groups, type or load
the commands (one per line) and press **Send Commands**. Only the open-terminals
view can send. Send goes to the groups selected under **Send to these
groups:**. The sessions list above them is a view only: no row there can be
selected. After a send the same
groups stay selected, so the next command goes to them again. A window closed
in the meantime drops out. **Session > Broadcast** carries an **open global Settings**
button that opens that leaf.

**The title shows it.** A terminal that actually receives broadcasts
(session ticked *and* master switch on) shows `(BROADCAST)` in its window title,
next to the other markers.

**Warning: none of this is a security boundary.** Any program running under the user's account
can read the key and post the same message. The gates stop accidents (for example
the line meant for three lab boxes landing in the production session left open
behind them) and keep the feature off until it is enabled.

**How to enable:** tick **Enable "Accept broadcast" on application level** on
**KiTTY++ Settings > Automation > Broadcast** (`[KiTTY] sendcmdmode=yes` in
kitty.ini), then tick **Accept broadcast messages for this session** in
**Session > Broadcast** (or **Tools > Accept broadcast** in a running window).
Send with `kitty.exe -sendcmd "<text>"`, `kitty.exe -sendcmdkey <key> -sendcmd
"<text>"`, `kitty.exe -sendcmdfile <file>`, `/command <text>`, or the send
console on the Broadcast leaf.

(no screenshot)

### Protection against keyboard input

KiTTY++ shields a session against accidental or unintended keystrokes. With **Protect** on, the terminal window ignores all keyboard input, so a stray key press cannot disturb a running command or important output. The **CTRL+F9** key combination toggles this mode too. The window title changes while protection is active, so a locked session is visible at a glance.

**How to enable:** System menu **Protect**: locks the keyboard so accidental keystrokes cannot reach the session.

<img src="docs/features/img/ex_protected.png" width="607" height="156" alt="A protected terminal: (PROTECTED) in its title">

### Word navigation modifier

In a terminal, moving the cursor a whole word left/right is driven by an xterm
escape sequence that the remote shell binds to *backward-word* / *forward-word*.
PuTTY sends it on **Alt + ←/→**. KiTTY++ adds a setting for the modifier that
sends it: **Alt** (the default, unchanged), **Ctrl**, or **Both**. Word
navigation then works with **Ctrl + ←/→** where that matches the shell bindings
or the user's habits.

**How to enable:** Configuration box → **Terminal → Keyboard → "Word navigation
(Left/Right arrows)"**, pick Alt / Ctrl / Both.

This option only takes effect when **Shift/Ctrl/Alt with the arrow keys** is set to
**xterm-style bitmap** (KiTTY++'s default). In the *"Ctrl toggles application mode"*
setting the arrow-key modifiers are not encoded, so no word-navigation remapping is
possible.

(no screenshot)

### AltGr sends Alt

On an international keyboard layout, **AltGr** types the characters printed on the front of the keys. On a German layout `AltGr+Q` gives `@`, `AltGr+E` gives `€`. Windows produces those by treating AltGr as Ctrl+Alt, which is also how a terminal application sees a plain `Alt+key`. Programs inside the terminal therefore cannot distinguish a typed euro sign from Alt+E.

KiTTY++ offers a choice between the two:

- **Off (the default):** AltGr composes characters, as the layout intends. `AltGr+Q` sends `@`.
- **On:** `AltGr+key` is delivered as `Alt+key`, so an application that binds Alt shortcuts (Midnight Commander, Emacs, a TUI with an Alt-driven menu) sees them.

Turn it on only when those shortcuts are needed and the layout's extra characters are not needed in the same session. The two cannot both work. This is why it is a switch and not a mode KiTTY++ can guess.

This is **not** the same as *"AltGr acts as Compose key"* on the same panel. That is PuTTY's own Compose feature, where AltGr followed by two more keystrokes builds one character (Compose, `a`, `'` → `á`). It does not change what a single AltGr keypress sends.

**How to enable:** **Terminal > Keyboard**, *"AltGr sends Alt"*.

(no screenshot)

### Quick start of a duplicate session

KiTTY++ opens a second window at once that inherits all of the current session's settings. A second connection to the same host then needs no launcher and no details entered again. As a faster shortcut, hold **CTRL + SHIFT** and left-click anywhere in the window to start the duplicate (needs the mouse chords setting, `mouseshortcuts` in `[KiTTY]`, on by default).

**How to enable:** the duplicate itself needs nothing. It is the **Duplicate Session** entry of the terminal window's menu (right-click the title bar, or Ctrl+right-click inside the window). The Ctrl+Shift click needs the mouse chords: Application > KiTTY++ Settings > Keys & Mouse > **Mouse chords (duplicate session, send to tray)**, on by default (`mouseshortcuts=yes` in `[KiTTY]`).

**Inherit New Session...** is the same idea with a stop: the new window comes up at the **configuration box** carrying those settings, so something can be changed before connecting. Otherwise the box opens without a host, ready for a new one.

A login typed at the SSH prompts counts as part of those settings. Once the server has accepted it, the user name and password go into the running session. The duplicate then logs in without a prompt. WinSCP, FileZilla and kscp are started with the same login, not only with one stored in the session. A password the server refused is discarded. So is the answer to a one-time code or any other challenge on top of the password. Nothing reaches the settings store unless the user saves the session. **Application > Security > Interactive Login** (`userpasssshnosave=yes` in `kitty.ini`) switches the whole mechanism off.

**Save as New Session...** in the system menu keeps a window's connection as a saved session: one opened from an `ssh://` link, Quick Connect or a typed host, with its user name and the password it logged in with. It opens **Change Settings** on the Session panel with the host in the name field (`user@host` when a session with the host's name exists). **Save** there writes the session and requires a confirmation first when the name exists already. A window that had no saved session belongs to the new one from then on: a later `/save` writes there. Windows reopens it after a restart. A window that has a saved session keeps it. For such a window, Save under another name is a copy. `/savenew <name>` in the command box saves and always switches the window.

**After the first login to a new host** (a window with no saved session whose host key was accepted for the first time, with Accept or a typed yes, not Connect Once), a notice offers to keep the connection. **Save Session** opens the same Change Settings. **Not Now** (or the timeout, 15 s by default) leaves it. **Don't ask again** switches the offer off (`offernewsessioncreation=no`. Switch it back on in *Application → KiTTY++ Settings → System → Session Integration*). The host's key is stored by then, so the offer does not come back for that host.

#### Working through a cluster, one key at a time

Combined, these features handle a room full of near-identical machines with one keystroke each.

1. Work in **quick connect**. Either start from **Default Settings** once (which arms it until another session is loaded), or set `loadlastsession=no` under `[ConfigBox]` in `kitty.ini` to work that way always.
2. Bind Inherit New Session to a key, e.g. `opennewcurrent={CONTROL}N` under `[Shortcuts]`.

From any connected window, **CTRL+N** then opens a configuration box with everything from that session (user, port, keys, appearance and the rest) and the **host name already in it and selected**. Type over it for an unrelated machine, or edit the one character that differs (`web01` → `web02`) and press **Enter** to connect. Repeat from the new window to work through the whole cluster without the launcher and without typing any setting again.

(Binding CTRL+N takes `^N` away from the shell in that window. Pick another key if the shell needs it.)

(no screenshot)

### Window title placeholders

KiTTY++ expands placeholders in the **Window Title** setting, so the title reflects the active connection.

**How to use:** Enter a title string such as `%%h - %%s` in the session's **Window Title** field. The available placeholders are:

| Placeholder | Value shown in the window title |
|---|---|
| `%%h` | Hostname (falls back to the configured host) |
| `%%s` | Saved session name |
| `%%u` | Username |
| `%%p` | Port number |
| `%%P` | Protocol display name (e.g. `SSH`) |
| `%%f` | Folder name the session belongs to |
| `%%l` | Local forwarded ports (blank if none configured) |
| `%%d` | Dynamic/SOCKS forwarded ports (blank if none configured) |

Full details and examples: [`docs/window-title-placeholders.md`](docs/window-title-placeholders.md). If a remote shell later replaces the title, enable **Terminal → Features → Disable remote-controlled window title changing** (`NoRemoteWinTitle=1`) to keep the placeholder-expanded title.

(no screenshot)

### Host-Title and Window-Title together

**Combine Host-Title and Window-Title** on **Window > Title & Icon** shows the title the remote host sets beside the session's Window-Title, joined by ` | `: *Configured first* or *Host first*. Host first puts the Window-Title at the end, where the taskbar cuts long titles off. Until the host sets a title, the Window-Title stands alone. With remote title changing disabled there is no Host-Title to combine. **Icon-Title** on the same panel sets the taskbar text of a minimised window and its label in the launcher. If it is empty, the Window-Title is used.

(no screenshot)

### Serial lines: speed, port, Find speed

On a serial session the terminal window's menu has a **Serial** submenu:

- **The speeds** 300 to 2000000 baud, the one in force ticked. A speed applies to the open port at once. A speed the port refuses is reported in the Terminal Window's Event Log and in the terminal. The previous one stays in force (the same for Change Settings).
- **Find speed** listens at each speed of the list for a second and sends nothing. It scores what arrives: the share of printable characters, less the framing and parity errors the port reports. The best speed is set, or the old one stays. It ends with one line in the terminal and in the Event Log: `Find speed: 115200 baud chosen.`, `Find speed: no data received, speed stays at 9600 baud.` or `Find speed: no speed gave readable data, speed stays at 9600 baud.` The data received during the scan is not shown. A device that sends nothing (it waits for input) cannot be detected this way.
- **The ports** detected now (`COM5 - USB-SERIAL CH340`), the one in use ticked. A port restarts the session on it. Closing a port drops DTR, which resets many boards (an Arduino among them).

**Connection > Serial**: *Serial line to connect to* and *Speed (baud)* are editable drop-downs. The line list holds the ports detected when it opens, so a port not plugged in yet can still be typed (`COM12`, `\\.\CNCA0`). The Session panel shows the same two drop-downs in place of *Host Name* and *Port* while *Serial* is selected.

**Quick Connect Serial**: the configuration box on Serial with the first port detected and the speed of the last quick serial connect (`[ConfigBox] quickserialspeed`, 9600 before the first). It opens with `kitty.exe -quickconnectserial`, the launcher's tray menu (**Application > KiTTY++ Settings > Launcher > Quick Connect Serial in the tray menu**, `[Launcher] trayquickserial=yes`) and the tray double-click (*Quick Connect Serial*). A quick connect switched to Serial fills in the same two values.

(no screenshot)

## Graphical features

### An icon for each session

KiTTY++ assigns a separate window icon to each saved session, so terminals are distinguishable at a glance in the taskbar and on screen. There are 52 built-in icons (symbols for servers, databases, clouds and more on coloured tiles, computers in seven colours, the digits 0-9). A custom .ico file or icon library also works.

**How to enable:** Configuration > **Window > Title & Icon**: choose a per-session icon (from the embedded icon set or a .ico file).

<img src="docs/features/img/config_icon.jpg" width="585" height="497" alt="An icon for each session">

### Send to tray

For long background batches, or a KiTTY++ kept open only to maintain SSH tunnels, the window can be moved into the Windows system tray (the notification area in the bottom-right corner of the screen). An open session can be sent to the tray on demand, a session can start there automatically, or the command line can start one straight into the tray. A click on the tray icon brings the window back.

**How to enable:** **Window > Send to tray** in the terminal window's menu (right-click the title bar, or Ctrl+right-click inside the window) for a window that is already open. To make a session start there, tick **Send to tray on startup** in Configuration > **Window > Behaviour**. On the command line, `-send-to-tray` does the same for one start. A session starting in the tray stays visible until it is actually connected, so host-key and password prompts are never hidden behind the tray icon. With the option on, minimising the window also sends it to the tray. Click the tray icon to restore it.

A **right click or a Ctrl+click on the window's minimize button** sends it to the tray too, like the menu entry. So do **Ctrl+F6** and a **Ctrl+middle-click anywhere in the window**. The latter needs the mouse chords: Application > KiTTY++ Settings > Keys & Mouse > **Mouse chords (duplicate session, send to tray)**, on by default.

With many windows, one tray icon each gets crowded, so the destination is a setting: **Application > KiTTY++ Settings > Terminal**, **Terminal minimize to Tray/Launcher** (`[KiTTY] traymode`):

- **Launcher if running, else Tray (default)** (`auto`): while the [session launcher](#session-launcher) runs, the window is hidden into it. Otherwise it gets its own tray icon. Nothing changes for a user who never starts the launcher.
- **Tray icon per window** (`own`): one icon per window in the notification area, as before.
- **Launcher (starts one if needed)** (`launcher`): the window is hidden the way the launcher's **Hide** hides it: no taskbar button and no icon of its own. It is listed in the launcher's **Open Sessions**. Choosing it there brings it back. With no launcher running, one is started first (the same `kitty.exe -launcher`). If none comes up, the window gets its own tray icon after all.

A window hidden into the launcher shows itself again if that launcher is killed or crashes, after the delay set by `[Launcher] unhideafter`, like every window the launcher hid.

<img src="docs/features/img/config_sendtotray.jpg" width="585" height="497" alt="Send to tray">

### One confirmation for many windows

When several KiTTY++ windows are closed together (the taskbar's **Close all windows**), one exit confirmation covers all of them: **Are you sure you want to close these 12 sessions?** Yes closes them all, No keeps them all. Windows closed within about a second of the first one count as closed together. A window alone keeps its usual confirmation. A window closed while the shared confirmation is up gets its own. Windows with **Warn before closing window** off close at once and are not counted.

### Ctrl+Tab between windows

**Ctrl+Tab** brings the next KiTTY++ window to the front, in the order the windows were opened. **Ctrl+Shift+Tab** goes the other way. It switches only between windows that have **Switch Terminal Windows using Ctrl+TAB** on.

**How to enable:** two switches, both needed. Per session: Configuration > **Window > Behaviour**, **Switch Terminal Windows using Ctrl+TAB** (off by default). For the installation: **Application > KiTTY++ Settings > Terminal**, **Ctrl+Tab window switching (needs per Session Setting too)** (`[KiTTY] ctrltab`). `-noctrltab` turns it off for one window.

### Transparency

KiTTY++ can make a terminal window see-through, so the content behind it stays visible. The level is a setting. The numeric keypad changes it on the fly: **CTRL +** (or **CTRL+UP**) makes the window more opaque, **CTRL -** (or **CTRL+DOWN**) more transparent. The setting can be defined separately for each session. Transparency may interfere with some window-management or screen-capture tools. Leave it off where those are needed.

**How to enable:** Configuration > **Window > Appearance > Background** (set the level) and the system-menu **Transparency +/-** items to adjust it live. `0` is fully opaque and is the default for a new session. `255` is the most transparent value. Set a session to `-1` to lock it opaque. The menu entries are then not offered and the keyboard shortcuts do nothing, so an accidental **CTRL+DOWN** can never dim that window. `transparency=no` in the kitty.ini `[KiTTY]` section removes the feature altogether, for every session. With Direct2D, a window that may be transparent is layered from its creation. A window opened opaque stays opaque. A transparency change applies to the next window. `/transparency` acts on the terminal window.

<img src="docs/features/img/config_transparency.jpg" width="585" height="497" alt="Transparency">

### Roll-up

Roll-up collapses the window into its title bar: the terminal area is hidden and only the title bar remains visible. This saves screen space with several windows open. The window can be expanded again at any time. Besides the menu item, CTRL+F12 rolls the window up, as does a left click on the title bar with CTRL held.

**How to enable:** System menu **Roll-up**: shades the window down to its title bar (click again to restore).

(no screenshot)

### Always on top

Always on top (formerly "Always visible") keeps a KiTTY++ window in the foreground, on top of all other windows. It stays in view during work elsewhere: for monitoring a session, a log or a long-running command. Toggle it from the system menu or with the **CTRL+F7** keyboard shortcut. While active, the window title carries an **(ONTOP)** marker.

**How to enable:** System menu **Window > Always On Top**.

(no screenshot)

### Font management

KiTTY++ puts font and colour controls into the terminal's menu, under **Window**. **Font Up** and **Font Down** change the font size on the fly. **Font Reset** returns to the size the window had before the first change. **Invert colours** swaps the text and background colours. **Black on white** switches to a light screen. **CTRL** with the mouse wheel also changes the font size.

**How to enable:** terminal menu > **Window** > **Font Up / Font Down / Font Reset** to resize the terminal font on the fly.

<img src="docs/features/img/ex_fonts.png" width="704" height="639" alt="Font Up / Font Down / Font Reset, Invert colours, Black on white in the terminal menu">

### Line spacing

Terminal fonts pack their lines tightly. **Line spacing** stretches each row to a percentage of the font's own line height, so text is easier to read without a change of font size. 100 % leaves the font's metrics untouched. Above that, the extra height is shared evenly above and below the text.

Past 100 %, line-drawing characters no longer join up between rows: the gap between cells is real. The terminal cannot draw across it. That is why the default is 100 %.

**How to enable:** Configuration > **Window > Appearance** > **Line spacing (100-300 %)**.

### Search the scrollback

**Ctrl+Shift+F** (or **Find...** in the window menu: right-click the title bar, or Ctrl+right-click inside the window) opens a small find bar at the top right of the window. While typing, every hit in the scrollback and on the screen turns amber, with a tick beside the scrollbar where the failed-command marks are. The counter shows the number of hits ("12 of 340").

- **Up** (the default button, also **Enter**, **F3** and the up arrow in the field) goes to the next hit towards older output. **Down** (**Shift+Enter**, **Shift+F3**, the down arrow) goes towards newer output. The current hit is brighter and is brought into view. **Ctrl+Enter** or **Ctrl+F3** goes to the first hit (the oldest output), **Ctrl+Shift+Enter** or **Ctrl+Shift+F3** to the last one. These keys work only in the find bar. While there are hits, the bar slides open a second line that shows Enter and Shift+Enter (older and newer hit) and the Ctrl keys. It closes that line again when nothing is found.
- The case counts while the **Case sensitive** box right of the counter (**Alt+C**) is ticked. A capital letter typed ticks it ("smart case"): `error` finds `Error` and `ERROR`, `Error` finds only `Error`. Removing the last capital unticks it, unless it was ticked by hand. Unticked by hand, `Error` finds `error` too. Ticked by hand, `error` finds only `error`. The box keeps its setting while the window stays open. A hit may run across a line that wrapped. When nothing is found the field turns red.
- The rows in view are searched first, so their hits show at once. The counter reads "searching..." until the whole scrollback is done.
- Drag the bar by its grip (⋮), the counter or its edge to move it elsewhere in the window. A stored session keeps that place (`SearchBarPos`), counted from the top right corner, so the bar stays put when the window is resized. While the program status panel (OSC 7501) is shown at the top right, the bar opens below it.
- While the bar is open the view stays where it is, also while output keeps arriving. New output is searched too.
- **Esc** or the close button closes the bar. The view stays. The current hit keeps its highlight until the next key or new output. Nothing is selected, so the clipboard keeps its content. Opened again in the same window, the bar shows the last text, selected so typing replaces it. The hit it was closed on is current again. If the window was resized or a full-screen program ran in between, only the text is restored.
- While a full-screen program runs (vim, less, htop: the alternate screen has no scrollback), the bar reports that it is not available. Such programs have their own search.

**How to enable:** nothing to switch on. The key is `search` in `[Shortcuts]` (Application > KiTTY++ Settings > Keys & Mouse > Shortcuts). Ctrl+Shift+F takes precedence over a sixth User Command, whose Ctrl+Shift+F would otherwise fire.

### Lines re-wrap when the width changes

When the window gets narrower or wider, lines that wrapped are joined and cut again at the new width, in the scrollback and on the screen, as in Windows Terminal. A long line that wrapped in a narrow window becomes one row again when the window grows.

- A line the program ended stays a separate line. The cursor stays on the same character, so the shell continues writing in the right place.
- Pictures (kitty graphics, Sixel, iTerm2) move with their line. Search hits and the failed-command marks follow their text.
- Rows a shorter window pushed into the scrollback still come back when it grows, also after a width change.
- With a long scrollback the newest rows and the rows in view are re-wrapped at once, the rest within a second or two after.
- While the window frame is dragged, the lines re-wrap each time the frame rests a moment. The server receives the new size then. The older scrollback follows when the drag ends.
- Left alone: full-screen programs (vim, less, mc), which redraw themselves, double-width rows and the local prompts before the session starts.
- While the shell sits at its prompt and sends the prompt marks (OSC 133, shell integration), the prompt line stays as the shell drew it. The shell draws it again at the new width. Without the marks, a shell that redraws its prompt on a resize (bash, zsh, fish) can leave a doubled prompt row, as in Windows Terminal.

**How to enable:** on by default. **Window > Re-wrap lines when the width changes** (`RewrapOnResize`). When off, each row keeps the width it was written at, as in PuTTY.

### Scroll position across a resize

Resizing the window keeps the scroll position. A view scrolled up into the scrollback continues to show the same lines after the window grows or shrinks. Only a view that was at the bottom follows the bottom. A window made shorter than the rows below its cursor keeps those rows while the main screen is in front: the next growth gives them back before any blank row is added. Any output, a reset, a cleared scrollback, a width change or the alternate screen drops the kept rows, so old text never comes back over a screen that may have changed. New output still resets the view only when **Window > Reset scrollback on display activity** is on. Output arriving within a second after a resize (the remote side redrawing for the new size) does not reset the view either.

### A fixed window position

A session can open its window at a set position, instead of the position Windows chooses. It is the companion to *Remember window position and size*: that option follows the window when it is moved, this one pins it.

Both can be set. The fixed position then wins: an explicit setting beats a convenience. With both set, a remembered position silently has no effect once a fixed one is set.

**A position that no longer exists cannot strand a window.** Monitors get unplugged and resolutions change. A position saved against a screen that is no longer there would otherwise open the window out of reach. KiTTY++ checks the pinned spot against the current monitors and moves the window onto the nearest one if it does not fit on any of them.

**How to enable:** **Window > Appearance > Position**. The remembering variant, *Remember window position and size*, is on the same panel.

(no screenshot)

### The window position, per session and per monitor layout

*Remember window position and size* reopens a session's window at its last place, at the terminal size it had. When the window closes, its top-left and its size in columns x rows are saved for **this session** and for **the arrangement of monitors it was on**. Opening the session again on that layout puts the window back there, at that size. Docking a laptop or unplugging a screen therefore never moves a window onto a monitor that is no longer there: each layout keeps its own entry. The size is kept as a terminal grid, not in pixels, so a layout with another DPI gets the same columns and rows at the pixel size they need there. A maximised window (also one minimised from maximised) is remembered with its normal place and opens maximised again. Un-maximising returns the window to its place. A window closed while minimised from its normal size is not remembered.

**Never out of reach.** An entry whose top-left is on no current monitor is moved onto the nearest monitor's work area. A grid larger than that work area is reduced to fit.

**The panel shows what the window will do.** With the checkbox on, *Top* and *Left* on the Position panel and *Columns* and *Rows* on the Window panel show the session's entry for the monitor layout the configuration window is on now. *Save* writes the typed values back into it.

**Sessions without a session.** An unnamed session (a host typed in and opened without saving) and a window opened as *Default Settings* have no place of their own to keep an entry. They share one position per monitor layout, written when such a window closes and gated by the checkbox as it stands in Default Settings. A named session that has no entry for the current layout yet opens at that shared position once, until its own window has closed there. *Default Settings* itself is never changed by a closing window. **KiTTY++ Settings > Appearance > Shared window position** shows the shared entry for the current layout and how many layouts hold one. *Reset* removes them all. Sessions keep their own entries. The configuration window's own position is not touched.

*Save settings on exit* (Window > Behaviour) is unchanged: it saves everything the session holds, position and size included. With it on, a fixed position therefore moves along with the window.

**How to enable:** **Window > Appearance > Position**, *Remember window position and size*, on by default. Stored in the session as `TermPos_<layout>`, one value per monitor layout. Deleting a session removes them with it. A session saved under a new name takes the loaded session's entries along, so the copy opens at the place of its original. Session Lockdown (Session > Comment & Lock) does not stop it: a locked session still stores its window position.

(no screenshot)

### Background image

KiTTY++ can display a picture behind the terminal text, as a custom backdrop for each session window. It supports BMP, JPEG and PNG images. JPEG and PNG use Windows' own imaging component, which XP has only with the Microsoft .NET Framework 3.0 (or the WIC redistributable) installed. BMP works everywhere. An opacity setting controls how strongly the image shows through. Several pictures can rotate as a slideshow. This feature comes from the covidimus patch integrated into KiTTY++.

**How to enable:** Add `bgimage=yes` to `[KiTTY]` in kitty.ini (the key is `bgimage`, not `backgroundimage`), then configure **Window > Appearance > Background** (image file, opacity, slideshow). The mark strip beside the scroll bar (search hits, failed-command marks) shows the image under its ticks, as text cells of the default background do.

<img src="docs/features/img/ex_background.png" width="607" height="246" alt="A terminal over a background image">

### Terminal renderer (Direct2D)

The terminal window is painted with Direct2D and DirectWrite, which draw on the graphics card, or on request with GDI, as every Windows program used to be. The GPU path makes a full repaint of a large window several times cheaper, so paging through output in a maximised window keeps up with the display. It also brings DirectWrite's text rendering. `renderer=gdi` in the `[KiTTY]` section of kitty.ini switches to GDI, which every Windows has. Direct2D needs Windows 8.1 or newer. Where it cannot be used, the window silently uses GDI. A window on Direct2D shows it: a small "D2D" pill in its top-right corner for the first three seconds, then it fades. Text looks slightly different between the two renderers (glyph placement, ClearType). A font family that puts more than four weights under one legacy name (Thin to ExtraBold all as "Jetendard") can draw thinner under Direct2D, which then matches another face of the family than GDI. "Direct2D: use GDI font selection" (`d2dgdifont=yes`) makes Direct2D draw with the face GDI selects. A character the chosen font lacks is borrowed from a fallback font on both paths: an `[FontFallback]` `override=` range first, then the `fallback=` list (the user's fonts, then a fixed built-in list), on both renderers. Past that they differ. GDI shows the font's box when neither has the character. Direct2D continues to Windows' own DirectWrite fallback, which picks from every installed font, so very few characters end as a box there. `active=no` turns off KiTTY++'s own choices on both paths (`override=` and the list). It does not turn off Windows' own font substitution outside them (GDI's font linking, Direct2D's DirectWrite fallback), which keeps drawing on both regardless. A character it recognises can therefore still show with the switch off. `override=` reaches plain Latin/ANSI text under Direct2D but not under GDI, which draws such text on a path that never consults it. Both renderers draw fallback glyphs in one colour, no colour emoji yet. Window transparency works with Direct2D too. A Direct2D window that may be transparent is layered from its creation. A window opened opaque stays opaque. A transparency change applies to the next window. A Direct2D window recovers from a graphics driver update or a GPU reset: it creates its drawing device again at the next frame and repaints the whole window. After three failures in a row, each within five seconds of the last, it moves to Windows' software renderer (WARP) for good and writes one line to the Terminal Window's Event Log. Each drawing device the window makes writes one line there with the graphics adapter's name, vendor ID and device ID, marked "software rendering" for WARP or another software adapter.

On some systems the compositor keeps a Direct2D window's picture up and left of its place after the display woke or changed mode. The first column and the top row are cut. The windows behind show through strips at the right and the bottom. Seen on Windows 10 with Intel HD 530 graphics. Minimising and restoring the window puts it back. For such a system, **Application > KiTTY++ Settings > Terminal > Renderer**, group **Bugs**, **After a display mode or work area change (Direct2D)** (`[KiTTY] d2ddisplayrepair`) makes the window place its picture again right after each such change: **Move the window one pixel and back** (`move`), **Make the window one pixel wider and back** (`resize`) or **Hide and show the window** (`hide`, without Windows' animation). Move and wider skip a maximised window. Each repair writes a line to the Terminal Window's Event Log. **Do nothing** (`no`) is the default.

**Direct2D composition (new)** (`renderer=d2dcomp`) is a third choice for such a system. Direct2D draws as before, but the window is made without a redirection surface. Its picture is shown by a composition visual of KiTTY++'s own, at the client area's place, instead of a swap chain that Windows places itself. Nothing else is drawn into the window, so it draws its own scroll bar: light or dark with the Appearance, the thumb dragged or the track clicked or held, the failed-command and search marks inside the bar instead of a strip beside it. The cursor blinks on a layer above the picture as with Direct2D. Transparency works as with Direct2D, title bar included. Where the composition cannot be made, the window is made again for plain Direct2D, with a line in its Event Log. A window embedded in another program uses plain Direct2D.

**How to enable:** Direct2D is the default. **Application > KiTTY++ Settings > Terminal > Renderer** holds the renderer (GDI, Direct2D, Direct2D composition), **Direct2D: use GDI font selection**, the frame pacing and the repair above.

### Frame pacing

While output streams in, the window repaints on a pace instead of after a fixed pause. A Direct2D window (the default) lets the display set that pace. The swap chain signals the terminal when the compositor is ready for the next frame, so frames land one per refresh of the display the window is on (60, 100 or 144 Hz) without the terminal guessing at timings. A GDI window has no such signal and paces on a timer instead. `framepace=auto` in the `[KiTTY]` section of kitty.ini, the default, means one frame per refresh, at 60 Hz as at 144. While Energy Saver is on it means every second refresh: Energy Saver is the one explicit request for less that Windows passes on to applications. Plain battery is left to Windows, which already lowers what the hardware supports, the refresh rate included. With `auto` each frame is aimed at the middle of the refresh period Windows reports, so two frames never fall into one refresh. A frame that takes a third of the period or more to paint (a maximised GDI window) starts just after the refresh instead. A number instead of `auto` is a fixed cap in milliseconds that both renderers honour. `framepace=0` restores PuTTY's fixed 20 ms cooldown. A minimised window paints at most once a second. The moment it is restored, Windows' own repaint shows the current screen. In every case the paint's own cost is counted in. Painting never takes more than half the time. A large window on a slow machine therefore paces itself down instead of stalling.

What makes the timer side exact: every KiTTY++ timer runs on a high-resolution waitable timer where Windows has one (Windows 10 1803 and later), on a millisecond clock, instead of the 15.6 ms steps of the classic Windows timer that decided the frame rate before. Older Windows falls back to the classic timer and the old behaviour, so nothing changes for a machine that cannot do better.

What a given window gets is decided at start-up, never by a build:

| Renderer | Windows | What paces the frames |
|---|---|---|
| Direct2D | 8.1 and later | the compositor's ready signal: one frame per display refresh. A `framepace` number caps it |
| GDI | 10 version 1803 and later | the exact waitable timer at one refresh period as the desktop reports it (16 ms if it cannot). A `framepace` number replaces that |
| GDI | Vista to 10 before 1803 | a waitable timer on the 15.6 ms clock interrupt: the pace, rounded up to the next step |
| GDI | XP and the 32-bit build there | the classic timer window, as PuTTY has always used |

Output also keeps reaching the screen while the window is being moved or a menu is open. Windows runs its own loop during those. The terminal's own loop, where network data is digested and the window repainted, is parked until the mouse button is released, so `top` used to stand still while its window was dragged. A timer message that Windows' loop does deliver now pumps that work meanwhile.

### Synchronized output

A full-screen program (neovim, tmux, htop) that wraps its redraw in `CSI ? 2026 h` ... `CSI ? 2026 l` gets it on screen as one frame. Nothing of the redraw is drawn until the reset, so a half-drawn screen never shows. The hold ends at the reset, after 200 ms at most by default (a program that never resets cannot freeze the window), when the window is resized and on a terminal reset. A second `CSI ? 2026 h` during a hold does not extend it. `CSI ? 2026 $ p` (DECRQM) answers whether the mode is set, which is how programs detect it. The older DCS form works too: `ESC P = 1 s` starts the same hold and `ESC P = 2 s` ends it (iTerm2's form, which the other kitty terminal's terminfo entry lists, so tmux sends it under `TERM=xterm-kitty`). mintty's `ESC P = 1 ; N s` holds for at most N ms. The limit is set per session under Terminal > Features, "Synchronized output (mode 2026) max hold, ms" (`SyncOutputHoldMs`, up to 5000): longer for full-screen programs redrawing over a slow link, `0` to turn the mode off. DECRQM then reports the mode as not recognised.

---

## Other features

### Automatic saving

KiTTY++ can keep a registry-mode backup of its settings, sessions and host keys as **kittynew.sav** files. KiTTY++ writes a *new, timestamped* `kittynew-YYYYMMDD-HHMMSS.sav`, so the file name always reflects when that copy was written. It keeps the newest `[KiTTY] savbackupcount` of them (default 5). A backup is written when a session is opened from the configuration dialog, when **Change Settings** is applied in a running session, when a named proxy is added, edited or deleted and **immediately before an existing session is overwritten, a session is deleted, or a folder is deleted**. These three cases are the reason backups exist. (Saving a session under a new name writes no backup: there is nothing yet to preserve.) Those three are taken *before* the change, so the newest backup still contains what was just overwritten or deleted. The others are taken afterwards and run in the background, so they never block the dialog. Starting a session from the **Start** button does not write one. By default they live under `%APPDATA%\KiTTY` next to `kitty.ini`. `[KiTTY] sav=` overrides the base path. The name is `kittynew.sav`, not `kitty.sav`, so the backup of an older KiTTY installed side by side is never overwritten. A copy set to PuTTY's hive (`[KiTTY] KiClassName=PuTTY`) backs up that hive into the same folder. A first start and `/loadreg` restore only a backup of the hive in use. `savbackupcount` counts and prunes only those.

**Backup/restore:** each `kittynew-*.sav` is a Windows Registry export of KiTTY++'s configuration hive. To restore one, close KiTTY++/kageant/launcher first, then import the chosen file with Registry Editor or `reg import kittynew-YYYYMMDD-HHMMSS.sav` and start KiTTY++ again. Backups are plain, unencrypted `.reg` files: the registry already holds saved passwords in protected form, so a second layer added nothing. Backups written by older versions with the retired configuration-password feature are still readable. KiTTY++ prompts for that password while loading one.

**What a restore brings back and what it does not.** The file is written by Windows' own registry exporter, so every value returns with its original type and content: sessions, host keys, host CAs, named proxies, folders, window placement, kageant's startup keys, settings. The one thing that does not travel is **saved passwords on a different machine or user account**. In registry mode KiTTY++ protects them with Windows DPAPI, which is tied to the account that saved them. Restored on the same machine and account, everything comes back as it was. Restored anywhere else, the sessions come back, but their stored passwords have to be entered again. This applies to registry mode only. A **portable** store protects passwords with the master password and is deliberately built so they can be unlocked on another machine: that is the purpose of a portable store.

**Portable directory mode** (`kitty_portable.exe` / `savemode=dir`) is not affected by any of the above. It stores sessions as files. Its backups are plain file copies. When settings are applied, KiTTY++ refreshes `Backups\kitty-portable-latest` and keeps timestamped backups such as `Backups\kitty-portable-YYYYMMDD-HHMMSS` under the portable config directory. By default it keeps 5 timestamped backups. Set `[KiTTY] portablebackupcount=0` to disable them, or another number to change retention. The backup contains **everything in the portable configuration directory**: `kitty.ini`, `Sessions`, `Proxies` (named proxy definitions), `Security` (master-password salt/verifier), `SshHostKeys`, `SshHostCAs`, `Launcher` and the rest. A restored backup therefore keeps its sessions, proxies, launcher entries and master-password protection intact. Anything the store gains in future is included automatically. Only four things are left out: the programs themselves, the `Backups` folder, session logs (`*.log`) and any leftover diagnostic dumps (`*.dmp`) from versions before 0.84.1.65. To restore, close KiTTY++/kageant/launcher and copy the backup contents back into the portable config directory.

**How to enable:** Automatic in registry mode. On each of the events above, KiTTY++ exports its registry hive to a timestamped **kittynew-*.sav** (in `%APPDATA%\KiTTY`, or the `[KiTTY] sav=` path) as a safety backup, keeping the newest `savbackupcount`.

(no screenshot)

### Non-blocking connection errors

When a connection drops, is closed by the remote host, or the server reports a non-fatal error, KiTTY++ prints the message **inline in the terminal** instead of a modal dialog that blocks the window until **OK** is clicked. The window stays usable and closable. The text remains in the scrollback for reading or copying. A **fatal** disconnect also badges the window title with a **⚠ (disconnected)** marker, so a minimised or background window shows at a glance that its session ended. The marker clears automatically the next time the session connects. Host-key and weak-crypto confirmations still use a normal prompt. With **Reconnect automatically when the link drops** on (`[KiTTY] autoreconnect`, the default), a key pressed in a disconnected window restarts a session that had logged in. **Enter** also restarts one that never did, for example a window Windows brought back after a restart whose first login failed. Other keys typed into such a window do not redial a failed login.

**How to enable:** on by default. To restore the classic modal error boxes, set `[KiTTY] modalerrors=yes` in `kitty.ini`. With the boxes, a connection that cannot be opened shows its box. The window then stays open with the reason in it. A failed Restart Session or reconnect therefore does not close the window.

(no screenshot)

### Run the clipboard as a command

KiTTY++ runs the current Windows clipboard contents as a local command with the **Ctrl+F5** shortcut. This sends a prepared command line straight into execution. Because that runs whatever is on the clipboard, KiTTY++ shows a **confirmation prompt** (displaying the command) before running it and a **tray notification** after the start, so nothing runs unexpectedly.

**How to enable:** the shortcut is built in. The two safeguards are on by default and toggled per session in **Window → Copy & Paste** ("Running the clipboard as a local command").

(no screenshot)

### Terminal environment (COLORTERM, TERM_PROGRAM)

Each new SSH or Telnet connection also sends `COLORTERM=truecolor` and `TERM_PROGRAM=KiTTY++`. The program of a Local session gets both in its environment. Programs on the host can then detect which terminal they run in and that it draws 24-bit colour. `TERM` (xterm, xterm-256color) carries no information about true colour. Tools such as the pi coding agent, editors and prompt themes read `COLORTERM` for it. `COLORTERM` is left out while the session's **Window > Appearance > Colours** has "Allow terminal to specify ANSI colours" or "Allow terminal to use 24-bit colours" unticked: the terminal would not draw what it promises. For the same reason the terminal type (**Connection > Login > Terminal details > Terminal-type string**) is sent without a `-256color` ending (`xterm-256color` as `xterm`) while "Allow terminal to use xterm 256-colour mode" or ANSI colours is unticked. A name with a `.` is sent as stored. The stored setting never changes. A session's own value for either variable (**Connection > Login > Environment**) wins. An empty value there means that variable is not sent. An SSH server drops both silently unless its `sshd_config` has `AcceptEnv COLORTERM TERM_PROGRAM` (see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md)). A running session keeps what it sent.

**How to enable:** on by default. **Application > KiTTY++ Settings > Terminal**, **Send COLORTERM and TERM_PROGRAM** (`[KiTTY] sendtermenv`) turns it off for every session.

(no screenshot)

### What the terminal reports

Programs query the terminal for its capabilities. Every answer is built from what **this session** has switched on at that moment:

- **Device attributes** (`CSI c`, DA1): answered as a VT220, `ESC [ ? 62 ; ... c`, with only the attributes this session has: 1 (132 columns), 2 (a printer is set), 4 (Sixel), 22 (ANSI colour), 52 (the remote clipboard may be written). Not a higher class: a VT420 or VT510 answer would promise left/right margins and rectangular editing, which KiTTY++ does not have. An answer set with DECSCL 50 wins.
- **Terminal name** (`CSI > q`, XTVERSION): `KiTTY++` and its version.
- **Terminfo capabilities** (`DCS + q`, XTGETTCAP): `TN`, colours, true colour (`RGB`, `Tc`), the OSC 52 clipboard (`Ms`, only while it may be written), synchronized output (`Sync`), bracketed paste and focus reports, each in a separate answer, as neovim reads them. Over SSH this gives a program more than `TERM` does.
- **Feature tags** (`OSC 1337 ; Capabilities`, iTerm2's form): true colour (both SGR forms), clipboard, mouse, cursor shapes, UTF-8, title, bracketed paste, focus, strikethrough, synchronized output, hyperlinks, notifications, Sixel, inline images, progress, each only while its switch is on. iTerm2's `OSC 1337 ; ReportCellSize` is answered with the cell in points and the scale (DPI / 96), as iTerm2's own tools query it instead of `CSI 16 t`.
- **Cursor shape and colours from programs**: `CSI Ps SP q` (DECSCUSR, Ps 1-6: blinking or steady block, underline, bar) overrides the session's cursor until `CSI 0 SP q` or a terminal reset. vim and neovim use it for a bar in insert mode. **Window > Appearance > Ease blinking** (`BlinkEase`) fades a blinking cursor and blinking text out and in. True colour is accepted in both forms, `38;2;r;g;b` and the colon form `38:2::r:g:b` / `38:2:r:g:b` / `38:5:n` (and 48).
- **Underline styles and colours**: `4:0`..`4:5` (none, single, double, curly, dotted, dashed. `21` is double, as in xterm) and the underline colour `58:2::r:g:b` / `58:5:n` (also `58;2;r;g;b` / `58;5;n`. `59` = the text's colour again), as neovim sends them for diagnostics. Both renderers draw them alike. XTGETTCAP answers `Smulx` and `Setulc`, so programs find them with any `TERM`.
- **Modes** (`CSI ? Ps $ p` and `CSI Ps $ p`, DECRQM): every mode KiTTY++ implements answers set or reset, "permanently reset" when a session setting turns the feature off and "not recognised" for the rest.

**How to enable:** answered always. **Terminal → Features → Report as a VT220 with this session's features (CSI c)** (`ReportVT220`, on by default). When off, `CSI c` is answered `ESC [ ? 6 c` (a VT102) as before 0.85.1.14. Programs then no longer detect Sixel by themselves.

(no screenshot)

### The remote clipboard (OSC 52, OSC 5522, far2l)

A program on the remote host (`tmux`, `vim`, `nvim`, or anything that emits the standard **OSC 52** sequence) can put text straight onto the Windows clipboard. A yank in a remote editor can then be pasted locally without a mouse selection first. Only **text** travels this way. The sequence carries nothing else, so images and other clipboard formats are unaffected. A payload that arrives truncated or malformed is refused whole, not pasted in part.

**Writes are set to Ask by default. This is deliberately stricter than other terminals.** The answer lasts for the rest of the session, so a host that copies costs one dialog on its first copy and nothing afterwards.

<details>
<summary>Why Ask and when to change it to Allow</summary>

**What other terminals do.** Ghostty permits OSC 52 writes unconditionally. Alacritty ships `OnlyCopy`: writes yes, reads no. kitty writes by default. On that evidence KiTTY++ first shipped **Allow** too. There is a real argument for it: this direction cannot disclose anything to the host. No local data leaves the machine.

**Why the default changed.** Not leaking is not the same as harmless. A host that silently replaces the clipboard chooses what the user pastes *next*. The next paste may go into a root shell, a config file or a payment field. The classic form is a copied command that arrives with a trailing newline: it does not only land in the shell, it *runs* there. Nothing leaves the machine. Something arrives on it, chosen by the host, at a moment the user believes to have control.

**Why the question is affordable here, when it is not for reads.** The write question latches: one dialog per session, not one per copy. That matters, because a prompt users consider unwarranted ends up switched off wholesale. kitty's own users describe its clipboard warnings as "so annoying that everyone will look for a fix and disable" them. Ghostty has bug reports of read prompts firing repeatedly from nothing worse than Neovim polling the clipboard over SSH. A once-per-session question is not that.

**Set it to Allow if** the work is mainly on self-administered hosts, with copies from remote editors so frequent that even one dialog per session is friction. The cost: a compromised or hostile host (including one trusted by this user but not by others) can put anything on the clipboard at any time. The first sign is the title-bar marker and the frame tint. Those stay on either way, which is why Allow is a reasonable choice and not a reckless one.

**Set it to Deny if** a remote host must never touch the clipboard at all. Nothing else changes. Local copy and paste are unaffected.
</details>

**Deny**, **Allow** or **Ask**, per session.

**Reads are the other direction and are treated very differently.** Here the host requests the *user's* clipboard from KiTTY++: the exfiltration risk for which upstream PuTTY omits OSC 52 altogether. A clipboard holds a password often enough to matter. The host chooses the moment of the request, so reads default to **Deny**. **Ask** is the recommended setting. A read is then permitted only by answering the prompt. The prompt shows how much text would be sent and its first few characters. It offers to allow that one request, the next few minutes, a number of requests, or the rest of the session. **Deny** is the default button, the narrowest option is pre-selected. No answer to the prompt is written to disk. **Allow** sends the clipboard without a prompt, for sessions whose programs are trusted, such as a local WSL shell or the user's own hosts. The focus rule and the read limits still apply. But once the terminal window has the focus, a program in it reads whatever the clipboard holds, including a password copied for another program.

Three protections apply to every clipboard protocol at once:

- **Focus.** Nothing leaves the window while the user works in another window. An existing permission is *suspended*, not cancelled. It resumes without a new question when the window gets the focus back.
- **Limits.** How many reads a grant is worth, how close together they may come, how often a prompt may appear, how large a payload may be (16 MB, enough for a 1080p image and far more than any text) and how often a server may overwrite the clipboard (10/second). A request faster than the pacing limit is refused. It does not cancel the permission already given.
- **Visibility.** The title bar shows a clipboard icon with an arrow: up when data left the machine, down when the host put something in. On Windows 11 the frame is tinted, amber for a read and blue for a write. A standing permission appears at the end of the title in brackets. Tray notifications cover refusals and oversized payloads.

**KiTTY++ also supports the kitty terminal's clipboard protocol, OSC 5522, in both directions.** Unlike OSC 52 it can identify the requesting program, so an approved program gets no new question while that grant lasts. It reports real error codes instead of silence. It carries content types. A write may put text, a PNG image or any other type on the clipboard in one transaction (text as ordinary clipboard text, a PNG as the "PNG" format image editors paste, other types under their own names). A read may take text or an image back (a PNG as it is, a screenshot encoded to PNG). Reads and writes use the same permissions and the same limits as OSC 52 (one permission reachable two ways, not two settings), except that a 5522 write may be up to 64 MB, the least the specification allows. Base64 is validated strictly, as the specification requires. Paste events (private mode 5522) are supported. An application that sets the mode learns on every Paste what is on the clipboard and reads the type it wants with a one-time token, so an image pastes into a remote program. Two clocks bound two different things. Each paste yields one token, good for one read within ten seconds. The dialog-free reads themselves last a configurable number of minutes after the application set the mode (30 by default). After that the mode stays set, but every read meets the ordinary permission dialog. A read without a paste, a reused token or a stale one goes to that dialog too. The mode by itself hands over nothing. The title bar marks the mode with a diamond, filled while reads are dialog-free, hollow afterwards. The manual's "Paste events" section walks through a timeline.

**A remote `far2l` session shares the clipboard both ways** on its own protocol, under the same focus rule and the same size ceiling.

- **Reads follow a paste.** far2l gets the clipboard only within 5 seconds of a paste sent from this window (Ctrl+V, Shift+Ins, a menu or mouse paste), plus up to three more reads that follow it, as far2l's own terminal does. Any other read gets an empty clipboard, so a `cat` of a hostile file cannot read the copied data. Every served read is a line in the Terminal Window's Event Log and lights the clipboard marker. Refused reads are logged there too. There is no setting for this.
- **The question.** With **far2l shared clipboard** on Ask, a box on the terminal window brings up the question "far2l wants to read/write the Windows clipboard." with **Allow**, **Deny** (the default) and **Always allow this far2l**. The window keeps working while it is open. After the first box, another one comes only after a paste by the user, so a host cannot raise it again and again. A refusal stands until then. Allow lets far2l read only when the user pasted just before the question. "Always allow" remembers that far2l's client ID in the session (`Far2lClientIds`) and opens the clipboard without the question from then on. The paste rule still applies. **Forget always-allowed far2l clients** on the same panel empties the list.
- **Formats.** A far2l copy keeps all its formats together: text, its vertical-block mark and HTML (as the Windows HTML format). Large copies arrive in 16 KB parts. far2l can check an unchanged clipboard by its data ID instead of reading it again.
- **Window.** far2l's Alt+F9 maximises and restores the window. It requests the largest size the window can have on its monitor. Focus reports (`ESC [ ? 1004 h`) are answered, so far2l knows when the window is in front, with **Terminal → Features → Disable focus reporting** unticked (the default for new sessions).

**How to enable:** **Window → Copy & Paste → Remote clipboard** for the three permissions and the focus rule. **→ Limits** for the numbers. **→ Notifications** for the title and tray markers.

**Colour queries.** OSC 10/11/12 colour queries (`ESC ] 11 ; ? BEL` and its siblings) are answered with the session's live colours, as `ESC ] 11 ; rgb:RRRR/GGGG/BBBB BEL`, the way xterm answers them. This is how vim and neovim detect whether the background is dark. OSC 4 palette queries are answered too. Setting colours over these sequences is not accepted.

(no screenshot)

### Notifications from the host (OSC 9, OSC 777, OSC 99)

A program on the host can show a notice near the clock, for example when a long build or a backup ends: `printf '\e]9;Build done\a'` (OSC 9, iTerm2), `printf '\e]777;notify;Backup;Finished\a'` (OSC 777, urxvt), or the kitty terminal's OSC 99 (as `kitten notify` sends it). The notice is KiTTY++'s own window, not a Windows toast. Its title is the session's name (the host name for an unnamed session), so its origin is always visible. Nothing of it is kept in the Action Center after it closes. The program's title is its first line. Its text follows. A click brings the terminal window forward.

**Terminal → Notifications → Desktop notifications (OSC 9, 777, 99, 7501, 3008)**: Off, When not focused (the default), or Always (`HostNotify`). A program can request less (OSC 99 `o=unfocused`, `o=invisible`), never more.

OSC 99 is supported in its core: ids, text sent in chunks and base64, `p=close` and `p=alive`, `p=?` (which answers with what is supported), urgency (`u=2` stays until clicked and is drawn in red, `u=0` closes after 5 seconds), the display time (`w`) and the click and close reports (`a=report`, `c=1`), which send the host only the notice's id. Icons, buttons and sounds are not supported. ConEmu's numbered OSC 9 commands are not shown as notices.

Limits: titles are cut at 256 bytes and texts at 2048. Control characters and invalid UTF-8 are removed. A window shows at most one notice every 2 seconds. A newer one replaces the one waiting. The Terminal Window's Event Log counts the dropped notices.

**Taskbar progress (OSC 9;4).** `ESC ] 9 ; 4 ; <state> ; <percent> BEL`, the form ConEmu and Windows Terminal use, shows progress on this window's taskbar button: 0 hides it, 1 normal, 2 error, 3 busy without a percentage, 4 paused. It is cleared when the session ends. **Terminal → Notifications → Progress and status on the taskbar button (OSC 9;4, 7501)**, on by default (`TaskbarProgress`). Windows 7 and later.

far2l's own notifications, sent over the far2l terminal extensions, show as the same notice, under the same setting and limits.

(no screenshot)

### Program status (OSC 7501) and prompt marks (OSC 133)

**Demonstration:** copy [`docs/examples/kittypp-demo.sh`](docs/examples/kittypp-demo.sh) to an SSH server and run `bash kittypp-demo.sh` in a KiTTY++ window. It walks through the display and notification features one step at a time (underline styles, inline pictures and animation, the program status in the title bar, the notice and the overlay) and describes at each step the expected result.

A program on the host reports its state: working (with or without a percentage), blocked (waiting for a permission, an answer or a login), done, failed or idle. The feature was made for coding agents and build and deploy tools ([OSC 7501](https://www.superlogical.com/rex/docs/build/program-status)). A program can report several parts of its work at once, each under its own id.

The window's taskbar button shows the most urgent of them as a small icon: blocked (amber), failed (red), working (blue), done (green). Done and failed clear once the window has been in front. While working, the bar shows the percentage, or runs busy without one. While blocked it turns yellow. A program that becomes blocked while the window is in the background makes the button flash. The title bar shows the same state as `(45%)`, `(working)`, `(blocked)`, `(failed)` or `(done)` (**Application > KiTTY++ Settings > Terminal > Show status information in the title bar**, on by default). Blocked, done and failed raise a notice near the clock: the program's name and the state on the first line, its message below and a **Go to the window** button. This happens when the session's **Terminal → Notifications** allows it (When not focused by default), with one notice every 2 seconds per window, for **Notices stay on screen, seconds**. While the title bar shows no status, the first such notice also offers **Show it in the title**, once per installation. Each of these changes is a line in the Terminal Window's Event Log too.

While two or more jobs report, a panel at the top right of the terminal lists them: a state icon, the job below its parent, the percentage or a busy bar, the program's message. A blocked job is highlighted. Done ones are faded. The panel is about 90 % opaque, follows the light or dark theme and never takes the keyboard. Drag it by its header to move it (the place is kept in the session). The x hides it until a new job starts (**Application > KiTTY++ Settings > Terminal > Show the program status overlay**, on by default, `psoverlay`).

Working and blocked end at the shell's next prompt (which the shell marks with OSC 133 when the shell integration is installed on the host) and when the session ends.

**The prompt marks in the scrollback.** With the shell integration, every prompt, every command's output and every failed command (an exit code other than 0) is marked on its line. The marks move with the lines into the scrollback. **Alt+PgUp** and **Alt+PgDn** jump to the previous and next prompt, which then stands at the top of the window. **Alt+Shift+PgUp** and **Alt+Shift+PgDn** jump to the previous and next failed command. **Alt+End** selects (and so copies) a command's output: the command the last jump went to, the one at the top of the view when scrolled back, else the last one. **Alt+Home** selects the command line itself, without the prompt. Alt+Home needs the B mark (the start of the typed command): the optional line of the shell integration for bash, zsh and fish, or a program that sends it, such as pi. The keys are actions on Application > KiTTY++ Settings > Keys & Mouse > Shortcuts. In a window that has no marks, or under a full-screen program, they go to the host as before. A failed command's prompt line carries a thin red line along its top edge. A strip of 4 px beside the scrollbar shows a red tick at each failed command's place in the scrollback, level with the scrollbar thumb when that line is the top line (**Terminal → Shell Integration → Mark failed commands (OSC 133)**, on by default, `FailedCommandMarks`. While it is on, the window is 4 px wider for the same columns). `grep` without a match also exits 1 and is marked too. The only reply is the one to the feature query (`OSC 7501 ; ?`). Nothing a program reports goes back. Reports over the specification's limits and texts with control characters are refused.

**How to enable:** **Terminal → Notifications**: **Progress and status on the taskbar button (OSC 9;4, 7501)** for the icon, the bar and the flashing. Its droplist sets when a notice is raised. **Application > KiTTY++ Settings > Terminal**, group **Title bar & Notifications**, for the title and how long a notice stays. On the host: a program that reports its status and the shell integration for the prompt marks. See [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md), which also lists what every other OSC feature needs on the host.

(no screenshot)

### Contexts (OSC 3008)

The host reports which program has control and how programs nest: a shell, a command, `run0` taking root, a container, a virtual machine ([OSC 3008, UAPI.15](https://uapi-group.org/specifications/specs/osc_context/)). systemd 257 and later sends it from `run0`, `systemd-nspawn`, `systemd-vmspawn` and its shell profile script. KiTTY++ keeps the contexts a session has open, up to 32 deep. Ordinary resets (`ESC c`) leave them alone. A new connection starts with none. Nothing is sent back. What a context states is the host's claim, shown as information, never a security check.

**Notice for failed commands:** a command whose context ends as failed or crashed raises a notice near the clock with its command line and its exit status or signal, under the session's **Terminal → Notifications** setting (When not focused by default). An interrupted command (Ctrl+C) raises none.

**Red frame while the host reports root:** the window's title bar and border turn dark red while the innermost context runs as root (`run0` without `-u`, a context whose target user is `root`, or a shell logged in as root). They return to normal when the context or the connection ends. A clipboard tint wins for its few seconds. Workplace proxy mode's green wins over the red. Windows 11 only.

**Tinted background as root or as a switched user:** the quieter sign. The default background shifts slightly towards red in the same cases and towards yellow while the context runs as another user through a switch (`run0 -u`), as run0 itself does. A login as another user is not tinted. Every Windows version. The strength is one setting for all sessions: **Application → KiTTY++ Settings → Appearance → Background tint**, Subtle (10%, the default), Medium (20%) or Strong (30%), `ctxtint` in kitty.ini. Open windows follow a change at once. Cells with their own colour keep it. OSC 11 still reports the configured background.

**Context breadcrumb in the title bar:** one line at the right end of the title bar, left of the minimise, maximise and close buttons, shows the shell's location: `alice@web01 › root › nginx-test`. A segment stands for every place where the user or the machine changes (the login, `run0` to root or to another user, a container or VM by its name, an onward `ssh`), never for a single command. It shows only while something has switched (a plain login shows nothing), the root segment on dark red and a switched user on dark yellow. Clicks pass through it, so the title bar still drags the window there. A long chain shows the first segment, `…` and the last two. Without a title bar (full screen, title bar off) it moves to the top right of the terminal area. Opacity and place, for all sessions: **Application → KiTTY++ Settings → Appearance → Context breadcrumb**, opacity 40-100% (70 by default, `ctxbreadcrumbopacity` in kitty.ini) and Place. **Terminal area, top right** (`ctxbreadcrumbplace=window`) puts it at the top right of the terminal area instead: it can be dragged with the mouse (a stored session keeps that place, `ContextBreadcrumbPos`), the whole chain is in its tooltip and it is hidden while a full-screen program uses the alternate screen (vim, less, htop). The program status panel (OSC 7501) then opens below it.

**A one-line notice** shows why the window turned red or yellow. It also reports a program's switch to blocked, failed or finished (OSC 7501), or an OSC 9;4 progress error or pause. Seconds on **Application > KiTTY++ Settings > Appearance** (`osc3008ctxnotice`, `osc7501notice`. Default 2, 0 = never).

**The Event Log badge** appears at the top right of the terminal when a notable line enters the Terminal Window's Event Log: something went differently than set, or a request of the far end was refused or limited. It reads "Event Log: 1 new" and counts up while it shows. Its tooltip holds the latest line. Routine lines (look-up, connection, key exchange, host key, login) never show it. A click opens the Event Log, which shows notable lines in bold behind an amber bar. While the Event Log is open, no badge appears. **Terminal Event Log badge:** on the same panel sets how long it stays: **Never**, **5 seconds** to **1 minute**, or **Until the Event Log is opened** (`eventlognotice`: `0`, a number of seconds up to 3600, default 5, or `open`). A bell sound file that does not play and an OSC 8 folder link without a program to open it are Event Log lines, not notices.

**How to enable:** **Terminal → Notifications → Notice for failed commands (OSC 3008)** (off by default) and **Context breadcrumb in the title bar (OSC 3008)** (on by default). **Terminal → Shell Integration → Red frame while the host reports root (OSC 3008)** and **Tinted background as root or as a switched user (OSC 3008)** (both on by default). `ContextFailNotice`, `ContextBreadcrumb`, `ContextRootFrame`, `ContextRootTint`. On the host: systemd 257 or later, see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md).

(no screenshot)

### far2l keys and mouse

A `far2l` started in a KiTTY++ window switches on the far2l terminal extensions. From then on KiTTY++ sends it every key as a far2l key event instead of an escape sequence, as classic KiTTY did. far2l then gets the same input as on Windows: the press **and** the release of each key, left and right Ctrl and Alt apart, every Ctrl/Alt/Shift combination, the virtual key and scan code, NumLock, CapsLock and ScrollLock, the character the keyboard layout gives (AltGr characters and dead-key compositions included) and the repeat count. Ctrl+Shift+arrows, Ctrl+Alt+letters and similar keys reach far2l. Escape sequences cannot carry them.

Mouse buttons, wheel and moves go to far2l as far2l mouse events, in cells, with the buttons held and the modifiers, where far2l requested the mouse. Shift with the mouse still selects text locally. Ctrl+right-click still opens the menu.

This applies only while far2l has the extensions on. When it exits (or the terminal is reset), keys go out as before. Event mode starts only once far2l has chosen its input features (its first request after switching the extensions on). A stray switch-on string in host output (a `cat` of a file) therefore leaves the keyboard as it is. Event mode never starts while KiTTY++ itself prompts for a user name or password in the window. The events go only to the host. Meanwhile KiTTY++'s own keyboard shortcuts and Ctrl+Tab switching are off: Shift+F2…F12, Ctrl+F2…F12 and the rest go to far2l. Protect still holds: a protected window sends far2l nothing. The Protect shortcut (Ctrl+F9) still unprotects it. Alt+F4 and Alt+Space go to far2l as well, not to the window. A key typed through an IME arrives at far2l as text.

While the key events are on, the window title ends in `[far2l keys]`. A notice near the clock, titled with the session name, reports when they turn on ("Keyboard: all keys go to far2l on the host. KiTTY++ shortcuts are off until far2l ends.") and off again ("Keyboard: far2l ended. KiTTY++ shortcuts are back."), whatever the host-notification setting. A state that lasts less than a second gets no notice.

**How to enable:** nothing to set. far2l requests it when it starts.

(no screenshot)

### Keys for programs that request them (kitty keyboard protocol, modifyOtherKeys)

A program that pushes kitty keyboard protocol flags (`CSI > flags u`) gets keys as the protocol defines them: `CSI code ; modifiers u` with Shift, Alt, Ctrl, Super and the lock keys distinguished, Escape and Ctrl+key unambiguous, repeat and release events, the shifted and base-layout key, every key as an escape code, the text a key types. Push, pop, set and query (`CSI ? u`) work, with one stack per screen, cleared by a reset. Neovim, Helix, fish and the pi coding agent request it.

A program that sends xterm's `CSI > 4 ; 2 m` (modifyOtherKeys) gets keys with modifiers as `CSI 27 ; mod ; key ~`: Shift+Enter, Alt+Enter, Ctrl+- and similar keys arrive as themselves instead of as Enter, Esc+Enter or nothing. Level 1 and the query `CSI ? 4 m` work too. When a program requests both, the kitty keyboard protocol is used.

KiTTY++'s own shortcuts and scroll keys keep priority. Without a request every key is sent as before.

**How to enable:** nothing to set. The program requests it.

(no screenshot)

### far2l images

far2l can show pictures in a KiTTY++ window, for example in its image viewer. They are placed over the text, cell-aligned and stretched to the cells far2l specifies, or at their own size at a pixel offset. far2l can move, rotate (90/180/270 degrees), mirror and delete them. They stay over the text until far2l removes them and do not scroll with it. A terminal reset, far2l's exit and the end of the session remove them too. Both renderers (GDI and Direct2D) draw them. far2l draws them with its ImageViewer plugin, opened from the plugins menu (F11). F3 and the quick view (Ctrl+Q) show the file as text. The plugin needs ImageMagick's `convert` on the far2l host.

Raw RGB and RGBA pictures always work. PNG and JPEG work where Windows has the imaging component (Vista and later, also XP with the Microsoft .NET Framework 3.0 installed). A transparent part of a picture shows the terminal's background colour. Limits: one picture at most 4096 pixels a side and 8 megapixels, at most 64 pictures and 64 MB in all per window. A picture beyond a limit is refused. The refusal is reported to far2l.

**How to enable:** on by default. **Terminal → Image Protocols → Show far2l images**. When off, KiTTY++ reports to far2l that the terminal shows no images.

(no screenshot)

### Inline images (kitty graphics protocol)

A program on the host shows pictures in the window with the [kitty graphics protocol](https://sw.kovidgoyal.net/kitty/graphics-protocol/): the pi coding agent, `kitten icat` and several file managers use it. A picture sits on the cells it was placed on and scrolls with the text into the scrollback. The alternate screen's pictures are removed when a full-screen program ends. Programs can place one picture several times, at a size in cells or pixels, crop it and delete pictures by id, position, cell or column. Both renderers (GDI and Direct2D) draw them.

PNG and raw RGB/RGBA pictures are accepted, sent in the data stream, also zlib-compressed and in chunks. Files, temporary files or shared memory on this PC that the host points to are never read. Unicode placeholders work. A virtual placement (`U=1`, `c` x `r` cells) shows where the text holds U+10EEEE with the image id as its foreground colour and the placement id as its underline colour. Row and column are combining marks. The picture is then part of the text: it scrolls with it and survives tmux, screen and the redraws of full-screen programs. It is removed when the text is overwritten. Such a placement is deleted only with `d=i`, `I`, `r`, `R`, `n` or `N`. Animations play: frames (`a=f`, on a base frame or a background colour, edited, composed with `a=c`, deleted with `d=f`) with their gaps, played by the terminal (`a=a`, `s=3` looping, `s=2` waiting for more frames, `v` loops) or chosen by the program (`c`). A frame counts against the 128 MB, at most 1000 per picture. A minimised window or one in the tray waits. A relative placement (`P`, `Q`, `H`, `V`) is anchored to another one, a number of cells from its top-left. It moves with that one, is removed with it and never moves the cursor. Chains are kept to 8 links. A picture is drawn over the text, or under it with a negative z-index. The text stays readable on top. The picture covers coloured cell backgrounds too unless its z-index is below -1073741824, as the protocol defines. The block cursor stays over it. Limits: a picture at most 8192 pixels a side and 64 MB, a window at most 128 MB of pictures. A picture over a limit is refused with an error to the program. `CSI 16 t` (cell size in pixels) is answered, because programs query it to size their pictures.

A picture placed near the bottom of the window scrolls the screen so it shows whole. The cursor ends right of the picture on its last row.

**How to enable:** on by default. **Terminal → Image Protocols → Show inline images (kitty graphics protocol)** (`KittyGraphics`). When off, the protocol is ignored as before and programs fall back to text.

(no screenshot)

### Inline images (iTerm2 OSC 1337)

KiTTY++ shows iTerm2's picture sequence, `OSC 1337 File=`, as `imgcat`, `chafa -f iterm` and several file managers send it, also in parts (`MultipartFile=`, `FilePart=`, `FileEnd`). PNG, JPEG, GIF (an animated one plays, looping, with its frames' delays and disposal, as in iTerm2), TIFF (the first page) and BMP are accepted, each decoded by the decoder Windows itself ships for that format. WebP and HEIF/AVIF use Microsoft's Web Media and HEIF Image Extensions where they are installed (Windows 11 usually has them. HEIC pictures also need the HEVC Video Extensions, AVIF the AV1 Video Extension). A codec another program installed is never used. A format without its decoder is refused. Pictures are shown at their own size (narrowed to the window when wider) or at the `width` and `height` the program gives in cells, pixels or percent of the window, keeping the aspect ratio unless `preserveAspectRatio=0`. The pictures scroll and are drawn like the kitty graphics ones and share their limits. They belong to their cells, though, as in iTerm2 and xterm: text written into a cell replaces that part of the picture, erasing removes it and a new picture replaces the parts of older ones it covers (a video played frame by frame keeps one picture). kitty's delete commands by position remove them too. A download (`inline=0`) is never written to this PC. No answer goes back to the program. WezTerm's `doNotMoveCursor=1` keeps the cursor where it was.

**How to enable:** on by default. **Terminal → Image Protocols → Show inline images (iTerm2 OSC 1337)** (`ItermImages`). When off, the sequence is ignored as before.

(no screenshot)

### Inline images (Sixel)

KiTTY++ shows the DEC Sixel pictures that img2sixel, `chafa -f sixels`, timg, lsix, gnuplot and many other programs draw. A picture is decoded while it arrives, so a large one never sits in a buffer. It is placed at the cursor at its own pixel size, scrolls with the text, is drawn by both renderers and shares the limits of the other pictures. Like iTerm2 pictures (and unlike kitty's), it belongs to its cells. Text written over it replaces that part, erasing removes it and a new picture replaces the parts of older ones it covers, so a video drawn frame by frame (timg) keeps one picture. Supported: RGB and HLS colours, 256 colour registers (VT340 defaults. Each picture has its own unless mode 1070 is reset), repeats and raster attributes. With background select 1 the undrawn pixels are transparent. After a picture the cursor stays on its last row, in its first column, as in xterm (the behaviour chafa expects). This holds until a program sets mintty's mode 7730 (timg does, before every picture). From then on the cursor goes to the line below the picture, at its first column (7730 reset, as in mlterm, konsole and GNOME Terminal) or at the start of the line (7730 set). With mode 8452 set it always goes right of the picture on its last row. A terminal reset returns to xterm's rule. With mintty's mode 7780 nothing scrolls: a picture is cut at the bottom and the cursor stays (also for iTerm2 pictures). DECSDM (mode 80) puts the picture at the top-left without moving the cursor. A picture placed near the bottom scrolls the screen. XTSMGRAPHICS (`CSI ? Pi ; Pa ; Pv S`) answers the number of colour registers (256) and the largest picture.

Programs detect Sixel through the device-attributes answer, which lists `4` while this switch is on (see [What the terminal reports](#what-the-terminal-reports)).

**How to enable:** on by default. **Terminal → Image Protocols → Show inline images (Sixel)** (`SixelImages`). When off, Sixel is ignored as before and the old device-attributes answer stays.

(no screenshot)

### Paste size guard

Pasting into a terminal executes whatever the clipboard contains, line by line. An accidental paste of the wrong (or a huge) clipboard can flood the shell with unintended commands. KiTTY++ can require a confirmation before a paste of more than a configurable number of characters. The confirmation shows the size of the clipboard, so a mis-aimed paste can be aborted.

**How to enable:** on by default since 0.84.1.73-beta: a paste of more than 5120 characters requires a confirmation first, as in Windows Terminal. Its **Yes** button has the focus, so Enter pastes. The row lives on **Application > Security > Clipboard** as *"Warn before pasting more than [ ] characters"*. In `kitty.ini` it is `pastesize=<N>` in the `[KiTTY]` section. 0 never warns.

(no screenshot)

### In-app updater (Check for updates)

KiTTY++ checks whether a newer release is available and installs it. *Check for updates* queries the official release list. If a newer build exists, it fetches the right asset for **how KiTTY++ was installed**: the per-user MSI, the system MSI (with an elevation prompt), or, for a **portable** copy, it opens the download page. The downloaded installer runs only after it passes an **Authenticode check** (valid signature chain *and* the expected KAPPER publisher). It is downloaded to a unique temporary `.msi` path and held locked against modification from verification through the start. Anything that fails verification, fails to start, or is cancelled is deleted and never run. A **stable** build does not silently install a **beta**. If the newest available build is a beta, KiTTY++ reports it and brings up a question first (proceed with caution). The launcher also shows update availability in its tray tooltip and menu.

**The tray programs report a new release while they run.** The launcher looks for an update at its start and again after every 24 hours and announces a newer release once: balloon, tooltip line, menu entry. `kageant` holds the private keys and does no networking. Shortly after its start and then once a day, it reads the answer the terminal or the launcher stored and shows a notice, a tooltip line and an **Update available** entry in its tray menu. That entry starts the `kitty.exe` beside it with **`-update`**, which opens the updater and exits. A `kitty.exe` the agent cannot verify requires a confirmation first. **Check for updates of KiTTY++** on Application > Updates (`[KiTTY] checkupdate`) is the one switch for all three. *Check for updates now* works with it off.

**How to enable:** system menu → **Check for updates**, or **`kitty.exe -update`** from a shortcut or script. Requires network access and honours the system/IE proxy settings. If the check cannot complete, it falls back to opening the releases page.

(no screenshot)

### kscp, WinSCP and FileZilla integration

KiTTY++ transfers files without a separate program, with the host and credentials of the current session. The Tools menu (right-click the title bar) offers four transfer entries. **Send File (kscp)** (Ctrl+F3) uploads one chosen file into the running session. **Get File (kscp)...** (Ctrl+F4) fetches a remote file into the download folder. A path on the clipboard is first checked on the server. A file found there gets a notice and the Save-As window. Anything else opens a box that shows the reason and holds the path to correct or type. A URL, a text with control characters or an over-long name opens that box at once. `user@host:/path` of the session's own host and account is fetched by its path. **Start WinSCP** (Shift+F3) opens a full WinSCP session on the same server. **Start FileZilla** (Shift+F4) is present only while FileZilla's executable exists. The menu shows each key. The keys are `sendfile`, `getfile`, `winscp` and `filezilla` in `[Shortcuts]`. An entry is greyed out while the program behind it cannot be found. The **Terminal Windows Tools Menu** group on **Window > Behaviour** has a checkbox per entry (all on by default). When unchecked, the entry is not shown for that session and its `[Shortcuts]` key does nothing. **Send File (kscp)** opens its file window in the session's upload folder (**Upload folder** on *Connection > File-Transfer-Settings*. Empty = the global **Default Upload Folder** on *Transfers & Tools*, `uploaddir` in `[KiTTY]`. Empty = the user's Documents folder). WinSCP receives the session password through its `/passwordsfromfiles` switch, never on the command line. WinSCP 6.0 and later read it from a named pipe that only the started WinSCP can open, once. No file is written. While a WinSCP is already running, the started one hands the session to it as a tab: the pipe then also opens for a process of the configured WinSCP.exe. An older WinSCP, or a Windows without the pipe client check, reads it from a temporary file with a random name and rights for the user's account alone. When neither a pipe nor a file can be made, the password is not handed over at all: WinSCP prompts for it. The Terminal Window's Event Log gives the reason. `kitty.exe -winscp` ends once WinSCP has read the passwords. KiTTY++ deletes the file as soon as WinSCP has read it (its window is up), at the latest after a minute. A file a crashed KiTTY++ left behind is deleted at its next start.

**`~` over SFTP.** kscp and ksftp take a remote path that starts with `~` or `~user` as that home folder, as OpenSSH's scp and sftp do (`expand-path@openssh.com`, OpenSSH 8.7 and later). On a server without it, `~/x` is `x` in the login folder.

**Drag and drop.** Files or folders dropped from Explorer onto the terminal window of an SSH session are uploaded by kscp one after the other, a folder recursively (the default `-r` in *KSCP options*). They land in the first of these that applies: the OSC 7 tracked directory (tracking on and the shell has announced one), the **Fixed remote upload directory**, else the user's home directory on the host. Every kscp transfer runs in a transfer window that shows kscp's output. On success a tray balloon reports the completion and the window closes, unless **Keep the transfer window open after success** on *Connection > SSH > KSCP* is on. A failure stays open regardless. The balloon (also after a ZModem receive or upload and after a kitten transfer in either direction) follows **System notification on finished up-/download** on *Transfers & Tools* (`transfernotification` in `[KiTTY]`, default on, no per-session form). **Upload Drag & Dropped Files on the Terminal Window** on *Connection > SSH > KSCP* (`KscpDragDrop`, on by default) is the switch. When unchecked, the window is not registered for drops at all, so the mouse cursor refuses the file before it is released. The *Tools* menu entries are not affected: they have their own switches on *Window > Behaviour*. **Type the remote path after a drop upload** on the same panel (`KscpDropTypePath`, off by default) types the remote paths of the dropped files at the cursor once they are uploaded: quoted for the shell, separated by spaces, without an Enter, as a paste (bracketed when the program requested it). A failed upload types nothing. A file in the home directory is typed as `~/name`, a dropped folder as the folder's path. **Shift** held while dropping does it for that drop with the box off. pi and other coding agents can then read a dropped picture on the server: after the screenshot is dropped, its path is already in the prompt.

**Two-factor logins.** kscp runs without a window of its own, so it cannot prompt for a one-time code. A transfer whose login requires one ends with that reason. Its window shows the fix: switch on **Share SSH connections if possible** on *Connection > SSH*. *Send File*, *Get File* and drops then use the terminal's open connection: no second login, no second code. A second window of the same session to the same host then uses the first connection too. Logging out in the first window keeps the connection while the others still use it. Closing the first window ends it for all of them. The warning before it closes reports how many sessions are affected. When the server allows no further channel on that connection (OpenSSH `MaxSessions`), a transfer starts once more on kscp's own login. Its window shows the reason.

**Directory-aware uploads (OSC 7).** Enable **Track remote directory (OSC 7 shell integration)** in **Connection > File-Transfer-Settings**. Drag-and-drop uploads, *Send File*, *Start WinSCP* and *Start FileZilla* then target the shell's **current remote directory** instead of the home directory. KiTTY++ reads the directory from the standard **OSC 7** sequence (`ESC ] 7 ; file://host/path BEL`) the shell emits on every prompt, validated strictly as data: an absolute path without control characters, never executed. It is the safe, data-only replacement for KiTTY's old "send file to the current directory" option. That option was retired after its title-scan mechanism proved to be a remote-code-execution hole (CVE-2024-23749). Sessions that used it are migrated to OSC 7 tracking automatically. For a single fixed target, use **Fixed remote upload directory** on the same panel (mutually exclusive with tracking). A few lines in the shell startup enable OSC 7: see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md).

**How to enable:** kscp ships beside kitty.exe and is found at every start. The paths to WinSCP and FileZilla, the transfer port, the global download and upload folders and the notification switch are on **Application > KiTTY++ Settings > Transfers & Tools**. Per session, each tool has its own **Protocol:** and **Port:** on its own panel: kscp SFTP or SCP on **Connection > SSH > KSCP** (with the kscp options and the drag-and-drop switch), WinSCP's full list on **Connection > SSH > WinSCP** and FileZilla's four on **Connection > SSH > FileZilla**, each beside that tool's own options. With SCP, kitty.exe starts kscp in SFTP mode when the remote folder of an upload or the remote file of a download holds a character other than letters, digits and / . _ - ~ % (a download also * and ?), because SCP hands that path to the server's shell. An empty **Port:** shows the port in use in grey: the protocol's standard port. For SFTP and SCP that is the session's own port when the session is SSH, else 22. For kscp the global transfer port comes before that. The fields take digits only. The file destinations are on **Connection > File-Transfer-Settings**, together with **Target override ([user@]hostname[:port]):** in its **Remote target** group (`SFTPConnect`). This is the host WinSCP and FileZilla are pointed at instead of the session's own. A port written into it wins over either tool's **Port:**.

<img src="docs/features/img/config_winscp_integration.jpg" width="585" height="497" alt="kscp, WinSCP and FileZilla integration">

### Binary compression

kitty.exe and kitty_portable.exe exist in two forms: plain and UPX-compressed (UPX: the Ultimate Packer for eXecutables). UPX makes the files smaller without changing how the program runs.

**How to enable:** choose the download. The standard ZIP (`kitty-<version>.zip`) holds plain, uncompressed executables: antivirus engines block downloads that contain UPX-packed files. The `-upx.zip` variant holds the UPX-packed kitty.exe and kitty_portable.exe for the smallest download. The installers install the UPX-packed kitty.exe.

(no screenshot)

### Clipboard printing

KiTTY++ sends text from the terminal screen to a printer. Select the text with the mouse, then trigger the print action: the selection is sent to the printer device. This gives a hard copy of command output, logs or any on-screen text without saving a file first. The **Shift+F7** shortcut does the same.

**How to enable:** System menu **Print clipboard**: sends the current clipboard contents to a printer.

(no screenshot)

### Start Cygwin or cmd.exe inside KiTTY++

KiTTY++ can host a Cygwin shell inside its terminal window through PuTTY's local-proxy mechanism and the small `cygtermd` helper. The helper is **not shipped**: build it from `contrib/cygtermd` with Cygwin's gcc (its README has the steps) and put `cygtermd.exe` in Cygwin's `/bin`. When starting `cmd.exe` this way, pick the matching code page in the Translation settings (or via the `-codepage` option). Combined with the winpty tool it can also run `cmd.exe` or PowerShell. For a plain local command prompt without Cygwin, use a Local session (next section).

(no screenshot)

### Local programs (ConPTY)

**Local** is a connection type of kitty.exe: the session runs a program on this computer (cmd.exe, PowerShell, a WSL distribution) in the terminal window, through the Windows pseudo-console (ConPTY, Windows 10 1809 or later). A Local session is a saved session like any other: its own font, colours, window, logging, title and every terminal feature of KiTTY++.

**How to set it up:** Session panel, **Other:** → **Local**. The host box becomes **Command line**: the program and its arguments, e.g. `wsl.exe -d Ubuntu --cd ~` or `pwsh.exe -NoLogo`, empty = `cmd.exe`. The port box becomes **Start folder**: the folder the program starts in, empty = the user's profile folder (`%USERPROFILE%`). `%VAR%` is expanded in both when the session starts. Stored as `Protocol=conpty`, `LocalCommand` and `LocalFolder`. SSH's Remote command is not used. The SSH, Proxy, Telnet, Rlogin, SUPDUP and Serial panels leave the tree while Local is selected. Port knocking and Reconnect on the Connection panel do nothing for a Local session. A program that ends is not restarted automatically. A key pressed in the ended window starts it again.

**From the command line:** `kitty.exe -conpty` runs cmd.exe. `kitty.exe -e <program line>` runs that program, with the rest of the command line as typed: `kitty.exe -e wsl.exe -d Ubuntu`.

**Differences from a network session:** no proxy (workplace proxy mode included), no port knocking and no automatic reconnect. Restart Session starts the program again. When the program ends, the terminal shows `Process exited with code N`. The window title is the session name (else the program) combined with the title the program sets, as **Window → Title & Icon → Combine Host-Title and Window-Title** decides. The Windows Event Log records 200/201 with protocol `conpty` and the program as the host.

**What ConPTY changes on the way** (measured on Windows 11 26200): OSC 52, 7, 133, 9, 9;4, 777, 7501, 3008, 0 and 1337 pass unchanged, iTerm2 inline images (`OSC 1337 ; File=`) included. OSC 8 links gain an `id=`. OSC 1 and OSC 2 arrive as OSC 0, so the window title and the icon title are one title. Synchronized output (`CSI ? 2026 h/l`) has no effect: the pseudo-console moves it in front of the text. Sixel images, kitty graphics and far2l's extensions are dropped. Output after a far2l sequence is lost up to the next string terminator (`ESC \`). These are properties of Windows' pseudo-console, not of KiTTY++. For far2l, connect to the WSL distribution over SSH instead: with no pseudo-console in between, every sequence above passes. WSL stops a distribution about 15 seconds after its last `wsl.exe` program ends, sshd and its open SSH sessions included (measured with WSL 2.7.13). Keep it running with an open Local session, `wsl.exe -d <distribution> --exec sleep infinity` or `instanceIdleTimeout=-1` under `[general]` in `%UserProfile%\.wslconfig`. In a Local session, start far2l with `far2l --tty --nodetect=f` (or `export FAR2L_ARGS="--tty --nodetect=f"`). It then sends no extension sequences and works without the far2l clipboard, images and keys. A WSL distribution stays running while its Local session is open.

**When the program ends.** With *Close window on exit* at *Only on clean exit* (the default), a Local session's window closes only when its program ends with exit code 0. Any other code leaves the window open with "Process exited with code N" in the terminal and in the Terminal Window's Event Log. A WSL distribution stopped under the session, by `wsl --shutdown` or a WSL restart, ends `wsl.exe` with code 1.

**Shift+Enter and the kitty keyboard protocol in a Local session.** A program that detects the kitty keyboard protocol sends the query `CSI ? u` followed by `CSI c`. Windows' pseudo-console answers `CSI c` itself, before KiTTY++'s answer to the query arrives (measured with conhost.exe 10.0.26100). The pi agent sends the same query, then switches the protocol on (`CSI > 7 u`) and gets Shift+Enter. A program that sends the query but never switches the protocol on gets Shift+Enter as Enter. PowerShell shows a PC's version with `(Get-Item "$env:SystemRoot\System32\conhost.exe").VersionInfo.ProductVersion`. KiTTY++ has the protocol: once a program switches it on, Shift+Enter goes out as `CSI 13 ; 2 u` and passes the pseudo-console unchanged. Microsoft's own ConPTY package 1.25, the one Windows Terminal uses, passes `CSI c` on to the terminal. There the detection works. For Claude Code in a Local session, see [docs/CLAUDE-CODE-WSL.md](docs/CLAUDE-CODE-WSL.md): `TERM_PROGRAM=WezTerm` in the session's **Connection > Login > Environment** turns Shift+Enter on. Without it, **Terminal > Keyboard > 'Shift+Enter sends LF'** gives a new line with Shift+Enter.

**The session environment in a Local session.** The variables of **Connection > Login > Environment** are applied to the program's environment, the one of kitty.exe otherwise. A value sets the variable (names without regard to case). An empty value removes it, also an inherited one. `COLORTERM=truecolor` and `TERM_PROGRAM=KiTTY++` are added as for SSH (see [Terminal environment](#terminal-environment-colorterm-term_program)). Each variable set is added to `WSLENV` with `/u`, so `wsl.exe` passes it into the distribution. Existing `WSLENV` entries are kept. `TERM` is not changed.

`kitty_pterm.exe`, the separate local terminal of earlier versions, is no longer shipped.

(no screenshot)

### File association

KiTTY++ exports the settings of the running session to a plain-text file with the **.ktx** extension, with the **Export current settings** item in the main menu. Once the **.ktx** file type is associated with KiTTY++, a double click on the file starts that session. Ready-to-run sessions can then be shared, or kept as shortcuts to frequent connections. A .ktx file shows as "KiTTY++ session file" in Explorer. KiTTY++ is offered under "Open with".

**A file from a download or a mail.** A .ktx file opened to connect (`-kload`, a double-click) whose entries run a program or write a file (a command run before the connection, a local proxy command, the ZModem commands, a session log) goes through Windows' zone policy first ("launch applications and unsafe files", with the file's Mark of the Web). Where the policy allows it, the file connects as before. Where the policy prompts, **Connection file from an untrusted place** lists those entries and takes the file with all of them or not at all. Where it refuses, the file is not opened. The box points to Unblock in the file's Properties, or to the administrator.

**How to enable:** run **`kitty.exe -fileassoc`**. As administrator it associates `.ktx` for all users on the machine. Run normally it does so for the current account. The machine-wide installation requests the rights itself. If another program already opens `.ktx`, that is reported and left alone. The same `-force`, `-user`, `-yes` and `-uninstall` options as [`-sshhandler`](#ssh-handler-urlos-integration) apply, including the exported `.reg` backup and the command that undoes the change.

(no screenshot)

### Inherit Default Settings

A session can be a stub: a session file (or a registry key) with only what makes it different, for example `HostName` and `UserName`. Every setting it leaves out is filled in when it loads:

- **switch off** (the default): from the **built-in defaults**, as KiTTY and PuTTY always did
- **switch on** (Application > KiTTY++ Settings > Storage & Backup > **Inherit Default Settings**, `[KiTTY] inheritdefaultsettings=yes`): from **Default Settings** (the top-level one), which works as a template in the background. Every setting is inherited, including a user name and password kept there. This makes stubs useful. It is also why ticking the box requires a confirmation first.

It applies to stored sessions in both stores, to session files opened directly (`-kload`, a double-click) and to klink, kscp and ksftp. **Saving such a session writes every field**, so it becomes a full session and the inheritance is gone: a later change to Default Settings no longer reaches it, unless **Save only non-default settings** is on.

**Save only non-default settings** (only with Inherit Default Settings. `[KiTTY] saveonlynondefaultsettings=yes`): a session save writes only what differs from Default Settings. A value set back to the default is commented out (`# TermWidth=80`). Default Settings and exports stay whole. **Comment out defaults** applies this once to every session (registry store: deletes the default values) after a question with the number of sessions it changes. Locked sessions stay as they are. A line starting with `#` or `;` is never a setting. Old KiTTY, PuTTY or a copy with Inherit off read missing keys with their own defaults.

Every session key with its type, values and default, plus the changes since the previous release: [docs/SESSION-FILES.md](docs/SESSION-FILES.md).

**Session Lockdown keeps a stub a stub.** Session > Comment & Lock > **Session Lockdown** (session key `SessionLockdown=1`, off by default) blocks every write to that session's settings: Save, saving from a running window, `/save`, the remembered answers that save a session. Rename and move still work. Window positions and tags are still stored. A hand-written stub can carry `SessionLockdown=1` from the start.

### Export all / Import all sessions

Beyond a single session, KiTTY++ moves the **whole set of saved sessions** and the named proxy definitions between installs or machines. **Export all…** writes every saved session as a `.ktx` file into a chosen folder (plus a `Proxies\` folder for named proxies). **Import all…** reads them back from a folder. When the target store already contains sessions or proxies of the same name, KiTTY++ brings up one question: overwrite them, or import only the new ones. It then reports how many sessions and proxies were imported, kept or failed. Both pickers are the modern folder dialog with an address bar that accepts a pasted path.

**The exported files get their own password.** The export brings up a question how the bundle is protected. The choice covers the sessions and the proxy definitions together:

- **a password of the user's choice:** the files can then be imported on any PC. It is shown once when the export finishes, with a **Copy** button, because it is the only thing that opens them again. Importing requires it, under the name *import password*. After three wrong tries nothing is imported at all.
- **this PC only:** no password. The files are encrypted with Windows DPAPI and can only be imported with the same Windows account on the same PC. Importing such a bundle requires nothing. Opened on the wrong PC or account, it reports that plainly instead of importing sessions with blank passwords.

This password belongs to the exported files alone. It is **not** the master password. Exporting changes nothing about the sessions saved on the machine. Before 0.84.1.65, exporting silently turned the typed password into a master password for the user's own store. This is no longer the case. Imported passwords are always protected again by the store they arrive in: Windows DPAPI in the registry, the master password in a portable install.

**Rolling sessions out from a script.** For `.ktx` files generated by a script instead of an export, a password can be written in the clear. KiTTY++ takes it exactly as written:

```
Password\PLAIN:hunter2\
```

The `PLAIN:` marker states "this is the password, do not try to decode it". Without it, an unmarked value has to be guessed at: KiTTY++ still reads the encrypted form used by old KiTTY versions. A cleartext password that happens to look like one would be mangled. KiTTY++ never writes `PLAIN:` itself. The value is protected by the destination store the first time that session is saved. A file containing one is a cleartext password until it is imported: treat it like any other secret and delete it afterwards. It works for `ProxyPassword` too.

**How to enable:** Use the **Export all…** / **Import all…** buttons in the Session panel of the configuration box, or the command-line options for scripted or new-PC setups:

| option | meaning |
| --- | --- |
| `-exportall <dir>` | export every saved session and named proxy into `<dir>` |
| `-importdir <dir>` | import everything from `<dir>` |
| `-bundlepwfile <file>` | the bundle password, read from the **first line** of `<file>` |
| `-bundlethispc` | export without a password, for this PC and account only |

Exporting needs one of the last two. Without them it refuses instead of protecting the files more weakly. Importing a password-protected bundle without `-bundlepwfile` refuses instead of stopping for a prompt. The password is never taken from the command line itself, where it would be visible in the process list, in Task Manager and in shell history. A password file is readable by any program running as the same user, so store it in a protected place and delete it afterwards.

(no screenshot)

### ZModem file transfer

KiTTY++ integrates ZModem support (originally from LePuTTY) for file transfers over an interactive terminal session. With the rz/sz helper tools in place, a receive or upload starts from the menu and moves files to and from the remote host without a separate file-transfer client.

**KiTTY++ does not implement the protocol itself and ships no transfer programs.** It drives the configured `rz`/`sz` helpers, so the feature needs those binaries first. The usual implementation is **lrzsz** ([upstream](https://www.ohse.de/uwe/software/lrzsz.html), [source](https://github.com/UweOhse/lrzsz)): GPL, distributed separately from KiTTY++. Windows builds of it come from third parties. Treat them like any other downloaded binary. Until a helper is configured, its menu entry stays greyed out and shows the missing helper.

**ZModem through WSL.** A PC with the Windows Subsystem for Linux needs no Windows build of lrzsz. Install it in the distribution (`sudo apt install lrzsz`), set both helper paths to `C:\Windows\System32\wsl.exe` (**Application > KiTTY++ Settings > Transfers & Tools > ZModem**) and put `-e rz` and `-e sz` in front of the session's rz and sz options (**Connection > ZModem**). With the defaults they read `-e rz -e -v` and `-e sz -e -v`. `wsl.exe` is listed in a Windows catalog, so it starts without the helper confirmation. A changed or planted `wsl.exe` is not listed and gets the confirmation.

**How to enable:** On by default. Set the rz/sz helper paths once for this PC on **Application > KiTTY++ Settings > Transfers & Tools > ZModem** (`rzcommand`, `szcommand` in `[KiTTY]`). The Tools menu then offers **ZModem Receive / Upload / Abort** (Receive needs `rz`, Upload needs `sz`. They are configured independently). The session's **Connection > ZModem** panel holds the options only. Received files land in the folder set on **Connection > File-Transfer-Settings**. `zmodem=no` in `[KiTTY]` hides the session panel's settings and the menu entries.

<img src="docs/features/img/config_zmodem.jpg" width="585" height="497" alt="ZModem file transfer">

### File transfers over the session (kitten transfer)

KiTTY++ implements the terminal side of kitty's file-transfer protocol (OSC 5113). Files travel inside the terminal byte stream itself, so a transfer works wherever the terminal works: through a jump host used for the login, across nested `ssh` hops, over telnet or a serial line. kscp, WinSCP or FileZilla cannot reach these places, because the far end is not a host they can connect to. Everything is base64 in the stream, so it is slower than a direct copy. It is for the cases where no direct copy is possible.

**What the far end needs.** The other side is the `kitten` program that ships with the kitty terminal, kitty 0.30 or newer (the `kitten` binary exists since 0.28, its `transfer` command since 0.30). It must be installed on the host whose files are moved: the host of the login, however many hops away. It does not need kitty itself, a graphical session or the `KITTY_WINDOW_ID` variable. The plain binary is enough. Without root, on any Linux or macOS: the installer from [sw.kovidgoyal.net](https://sw.kovidgoyal.net/kitty/binary/), `curl -L https://sw.kovidgoyal.net/kitty/installer.sh | sh /dev/stdin dest=$HOME/kitty-bin launch=n`, leaves `~/kitty-bin/kitty.app/bin/kitten`. For one account, keep it under the home directory and put it on `PATH`. For every user on the host, copy the file, never link it (a link into a home directory is unreadable for other users): `sudo install -m 755 ~/kitty-bin/kitty.app/bin/kitten /usr/local/bin/kitten`. That one static executable is the whole requirement and can be copied alone to any machine, for example with ZModem or kscp. Distribution packages, where the package is 0.30 or newer: Debian/Ubuntu `sudo apt install kitty` (installs `kitten` beside it. Debian 12 ships 0.26.5, which has neither). Fedora/RHEL `sudo dnf install kitty`. Arch `sudo pacman -S kitty`.

**Usage.** To send a file from the host to this PC, run on the host `kitten transfer report.pdf ~/`. `kitten` requires the destination path, but KiTTY++ ignores it: the file is saved under its own name in the download folder. Several files or whole folders work the same way (`kitten transfer ./photos ~/`). A folder arrives with its structure. To fetch a file from this PC to the host: `kitten transfer --direction=upload ~/report.pdf .`. The first path is the file on this PC, relative to the upload folder (`~/report.pdf`, `report.pdf` and `/report.pdf` all mean the upload folder's `report.pdf`). The last path is the destination on the host. A full local path is written `/C:/Users/you/file` and is served only while **Allow full path Upload-Requests** is on (off by default). Otherwise that file is refused and the others continue. A folder is fetched recursively.

**The permission dialogs.** Nothing moves without the user's consent. Neither dialog stops the terminal. Both are modeless, so the session keeps running, drawing and taking input behind the question. Arriving files are announced by a dialog titled *KiTTY++ File Download request*: *The remote host wants to send files to this computer*, with their destination folder. **Allow** (the default) lets the transfer run into that folder. **Change folder...** opens the folder picker on it. A picked folder is an Allow into that folder for this transfer. **Deny** refuses it. `kitten` then reports *Permission denied*. Closing the dialog or pressing Escape means Deny. Leaving files get a separate dialog, *KiTTY++ File Upload request*: one line per file that would leave, with its full local path and a checkbox in front of it (all checked at open). Above the list are the number of files and their total size. A requested folder is walked before the dialog opens, so every file inside it is listed. **Allow selected** sends the ticked files. Each unticked one is refused when the host requests it. `kitten` shows *Permission denied* for that file. **Deny** refuses them all. A requested name that does not exist on this PC is listed too, marked *- not found* and unticked. For such a row, **Locate...** opens the file picker. The picked file takes that row's place and is sent under the name the host requested. The window can be resized in both directions. **Connection > File-Transfer-Settings** sets how often the dialog appears for arriving files: *Ask every time* (default), *Ask once per session*, *Never ask*. A transfer request is an escape sequence, so with the last two, any output that carries one can write files into the download folder without a dialog. Files a transfer brings carry no Mark of the Web, like files copied with scp. A request to read files from this PC always shows the dialog. **Always open Save Dialog** on the same panel opens the folder picker before the first file of a transfer. Cancelling it refuses the transfer. **Max transfer size (MB)** caps one arriving file (default 1024, `0` = no limit). A session follows the global default of *Transfers & Tools > OSC 5113 (kitten)* until it sets its own. A finished transfer, in either direction, raises a tray balloon unless **System notification on finished up-/download** on *Transfers & Tools* is off (`transfernotification` in `[KiTTY]`).

**What KiTTY++ refuses.** Any path that would leave the download folder (arriving files) or the upload folder (leaving files): `..` components, a backslash, a drive letter in a file name, characters Windows does not allow, reserved device names (`CON`, `NUL`, `COM1`...). The file is refused with an error the host shows. The rest of the transfer continues. A name that already exists gets ` (2)`, ` (3)`... appended. Nothing is ever overwritten. An unfinished file is deleted, not kept. Symbolic and hard links are refused in both directions (`ENOTSUP`). A folder is copied without the links inside it. kitty's password bypass (`--permissions-bypass`) is ignored. The dialog appears anyway. rsync delta transfers (`--transmit-deltas`): a file sent to this PC is transferred whole instead. A file fetched from this PC with that option is refused, so leave the option off. Compression is supported for arriving files. Leaving files are sent uncompressed inside the compressed framing the host requested.

The Terminal Window's **Event Log** records every transfer: the request, each file with its final path and size, refusals with the reason and the end or cancellation.

**How to enable:** Nothing on this side beyond the *OSC 5113 (kitten transfer)* group and the two folders on **Connection > File-Transfer-Settings** (download folder: empty = the global folder of *Transfers & Tools*, else the user's Downloads folder. Upload folder: empty = the global *Default Upload Folder*, else the user's Documents folder) and the global defaults on **Transfers & Tools > OSC 5113 (kitten)** (`transfermaxmb`, `transferfullpath` in `[KiTTY]`). On the host: `kitten`.

(no screenshot)

### Menu key shortcuts definition

KiTTY++ assigns a keyboard shortcut to almost any item in its main menu. Actions such as opening the connected text editor, printing the screen, running a local command, sending or receiving files, or toggling full screen then work without the mouse. Each action has a default shortcut (for example, the editor opens with SHIFT+F2 and the local command box with CONTROL+F5). Any of them can be overridden. Frequent commands then stay a single keystroke away.

**How to enable:** Define key shortcuts in the kitty.ini `[Shortcuts]` section (e.g. `editor=`, `print=`, `input=`, `inputm=` and more. The full commented list is in `kitty.ini.example`).

The terminal window's menu shows each entry's key beside it (Duplicate Session, Change Settings, Transparency +/-, Font +/-, Always on Top, Full Screen and the others with a key bound) and drops the keys while the shortcuts are switched off. Full Screen without its own key shows **Alt+Enter** while the session lets that key toggle it.

**Syntax:** modifiers in braces, then the key: `{CONTROL}`, `{SHIFT}`, `{ALT}`, `{ALTGR}`, `{WIN}` combined freely, followed by a single letter/digit or a named key (`{F1}`…`{F12}`, `{RETURN}`, `{SPACE}`, `{TAB}`, `{HOME}`, `{END}`, `{DEL}`, …). For example, to make **Ctrl+N duplicate the current session**:

```ini
[Shortcuts]
duplicate={CONTROL}N
```

Other frequent targets: `opennew=` (new session), `changesettings=`, `fullscreen=`, `visible=` (always on top), `protect=`, `rollup=`, `eventlog=`. Setting `shortcuts=no` in `[KiTTY]` disables the whole shortcut layer.

Two of these open KiTTY++'s *send-text* boxes. `input` (default CTRL+F8) opens a one-line box. `inputm` (default SHIFT+F8, with CTRL+SHIFT+F8 as a fixed alias) opens a resizable multiline box pre-filled from the clipboard when it opens. The multiline box does not block the session behind it. One is open at a time. Text is composed locally and sent to the terminal only on confirmation (OK, or SHIFT+RETURN in the multiline box. If part of the text is selected, only the selection is sent). This helps on slow links and for sending a multi-line snippet as one block. In the one-line box, a line starting with `/` is a KiTTY++ *internal command*, executed locally instead of being sent. Type **`/help`** for the full list. E.g. `/size` and `/wintitle` toggle the title-bar decorations at runtime, `/save` writes the live settings back to this window's saved session, `/savenew <name>` saves them as a new session and switches the window to it. The complete reference for every internal command (arguments, persistence, sharp edges) is in [docs/COMMANDS.md](docs/COMMANDS.md).

<img src="docs/features/img/menu_usercommands.png" width="672" height="601" alt="User commands with their Ctrl+Shift shortcuts in the terminal menu">

#### The shortcut editor

Application > KiTTY++ Settings > Keys & Mouse > Shortcuts edits both halves of `[Shortcuts]` without a text editor. **Shortcuts for KiTTY++ actions** lists every action (all 63, assigned or not) with its key. Click a row, press the new combination in the **Key:** field (Backspace clears it. An empty key disables the action) and **Save**, or **Default** to restore the built-in key. **AutoText Shortcuts**, on the **AutoText** leaf under Shortcuts, lists the key combinations that type a text (`list` and its `{KEY}=text` lines). Click a row to change its key or text. **Delete** removes it. **New** starts a new entry. The text takes the same escapes as the file (`\n`, `\t`, `\h`, `\p`, `\s05`, `\\`). The text is sent followed by Enter unless it already ends in `\n`. A text ending in a backslash is sent without the Enter. That backslash is not typed. A combination already in use (by another action, by a typing key, by one of KiTTY++'s fixed keys (Ctrl+Shift+F8, Ctrl+Shift+F12) or Alt+F4) is refused with a message showing the holder. Ctrl+Shift+letter is allowed. The panel states which user-command slot it takes. Every save writes kitty.ini in the `{CONTROL}{SHIFT}{F4}` syntax and is live at once in every open window. With a read-only kitty.ini the buttons report that instead of dropping the edit. Every command of the terminal window's menus has an action, except About, Help and Exit. The key of **Shortcuts on/off** also works while the shortcuts are off: it switches them on again. The five keys that used to be fixed in code are ordinary actions now, with their old keys as defaults: `transparencyup` (Ctrl+Up), `transparencydown` (Ctrl+Down), `fontup` (Ctrl+Num+), `fontdown` (Ctrl+Num-) and `fontreset` (Ctrl+Num 0, the font size back to the session's setting).

### PuTTY masquerade mode (KiClassName)

KiTTY++ can impersonate PuTTY for external tools that only know PuTTY. With `KiClassName=PuTTY` set, the Win32 window class and the window/dialog titles become **PuTTY**. Sessions, host keys and the jumplist are read from **and written to** PuTTY's registry hive (`Software\SimonTatham\PuTTY`) instead of KiTTY++'s own. klink, kscp and ksftp read the same switch and use the same hive, so `-load` finds the sessions kitty.exe saved and a transfer checks the host keys kitty.exe stored. KiTTY++ is then a drop-in replacement wherever tooling is hard-wired to PuTTY: window/connection managers that find or embed windows by the `PuTTY` class name, automation that matches "PuTTY" window titles and tools that provision sessions into PuTTY's registry before starting the terminal. All of them work unmodified, with KiTTY++'s features kept. It is **not** needed just to *see* an existing PuTTY installation's sessions: KiTTY++ already lists sessions from PuTTY's hive alongside its own (read-only) by default.

**How to enable:** set `KiClassName=PuTTY` in the kitty.ini `[KiTTY]` section (takes effect at startup, for all windows). For a one-off or per-shortcut override, the `-classname <name>` command-line switch sets the window class of a single window instead.

(no screenshot)

### New command-line options

KiTTY++ extends PuTTY's command line with a long list of extra switches. They control nearly every feature when starting from a shortcut, a script or the Run dialog: open a session straight in full screen or in the system tray, edit a session's settings, load a portable `.ktx` configuration, set a title, icon, password or window class name, generate SSH keys, or disable individual features on the fly. All of PuTTY's original command-line options keep working alongside these additions.

**How to enable:** run **`kitty.exe -help`** (also `--help`, `-h`, `-?`) for the current list, printed at the prompt it was typed in. Frequently used ones: `-loginscript`, `-fileassoc`, `-sshhandler`, `-launcher`, `-edit`, `-kload`, `-classname`, `-title`, `-send-to-tray`, `-fullscreen`, `-quickconnect` (the configuration box on Default Settings, ready for a host), `-winscp` / `-filezilla` (with `-load <session>`: the session in WinSCP or FileZilla, no terminal window), `-winname <name>` (a name for the window), `-winslot <n>` (the number in an unnamed window's `%KITTY_WINDOW%`), `-noconfirm` (close the window without the "Are you sure?" prompt. Useful for scripted starts. It does not affect the SSH host-key or weak-crypto security confirmations) and `-hwndparent <handle>` (embed the terminal as a child of another application's window, so connection managers such as **mRemoteNG** and **Remote4Support** can host KiTTY++ in their own tabs. Pass the host window handle as a decimal number). A host can also be given as a URL: `kitty.exe ssh://[user@]host[:port]`, or `kitty.exe kitty://<saved session>`.

(no screenshot)

---

### Report of Windows features missing on an old Windows

KiTTY++ runs on old Windows on purpose. The features that need a modern one (dark mode, Windows Hello, per-monitor DPI, encrypted memory for secrets) are looked up at start instead of being required by the loader. A Windows that does not have them still runs KiTTY++. Those features are then not available.

This creates a bad failure mode: a feature that silently never works looks exactly like a setting that does not stick. KiTTY++ therefore reports them: **one line in the terminal when a session opens**, listing what is unavailable and the **full list in the Terminal Window's Event Log and in the Windows Event Log** (Application log, source KiTTY++, event 902), with the API and DLL behind each, for diagnosis.

The line needs to be read only once, because the answer is a property of the machine. `warnmissingfeatures=no` under `[KiTTY]` in `kitty.ini` (or the checkbox on **Application > Security**) stops it. The line in the Terminal Window's Event Log and event 902 in the Windows Event Log (Application log, source KiTTY++) are written either way.

Windows' Application log gets the list as event 902 at the start of every program of the suite: kitty.exe in every mode, kageant, kittygen, kittygen-cli, klink, kscp and ksftp. It lists what the program looked up by then.

**How to enable:** on by default. **Application > Security**, *"Report missing Windows features in terminal"*.

(no screenshot)

### Crash log for bug reports

When any program in the suite crashes, it writes `kitty_crash.log` beside its executable (or into the temp directory when the program runs from read-only media). The log holds the program and version, the Windows version, the exception code and the crash location as module plus offset, with a scan of the stack for return addresses. A useful crash report needs exactly that, so **attach the file to an issue about a crash**.

It is safe to share. The log contains no session content, no key or password material and no paths. Module names are recorded as bare file names, so not even the Windows user name appears in it. If nothing is writable at all, no log is written and the crash proceeds as it would have anyway. A healthy program is not affected.

**How to enable:** always on. There is nothing to configure.

(no screenshot)

### A 32-bit build

Every program in the suite is also built for 32-bit Windows and ships as a separate download: a ZIP, plus an ISO of both builds for mounting into a virtual machine. It is the build for systems a 64-bit binary cannot reach. On 64-bit Windows, use the regular packages.

**How to enable:** download the `-32bit` package instead.

(no screenshot)

### The programs refuse to start under a foreign name

Every KiTTY++ program checks its own file name at startup and exits if that name does not begin with the program's own name: `kitty.exe` and `kitty_portable.exe` require `kitty` or `putty`, `klink.exe` requires `klink` or `plink`, `kscp.exe` `kscp` or `pscp`, `ksftp.exe` `ksftp` or `psftp`, `kageant.exe` `kageant` or `pageant`, `kittygen.exe` and `kittygen-cli.exe` `kittygen` or `puttygen`. The PuTTY name is accepted for each, because a tool that expects `putty.exe` or `plink.exe` is routinely pointed at a renamed KiTTY++. That has to keep working. Only the beginning of the name is checked. Case does not matter. A browser's duplicate `kitty (1).exe`, a version-named copy `kitty-0.85.exe`, `kitty_nocompress.exe` and `klink2.exe` all start normally.

Under any other name the windowed programs show one message box and exit. The command-line tools print one line to stderr and exit 1:

    Renamed executable: this program runs only as kitty*.exe. Found: 6bovxvce.exe

Every refusal is also event 900 (the check, the finding, the program file) in the Windows Event Log (Application log, source `KiTTY++`). Where nobody can click that box (a scheduled task, a service, a session with no desktop), that event is the only report. The command-line tools write it as well as the stderr line, so an unattended job that stops for this reason still reports the cause.

A signed tool that circulates under throwaway file names is what abuse of a legitimate binary looks like and detection heuristics score it as such. A recognisable name costs nothing and takes that use away. It is a nuisance bar, not a security boundary: a user who keeps the name is unaffected and the check can be removed at the cost of the signature. Nothing in KiTTY++ keys a mode on the file name, so no feature depends on renaming anything.

A downloaded release build also checks its own signature at startup, right after the name. It refuses to run on three findings and no others: the file was modified after it was signed, the signature was removed outright, or it was signed again by somebody else. The message states which:

    Signature check failed: this program is not signed by its publisher. Found: bad digest

It never refuses because a machine is unable to judge. An old or unpatched Windows that does not know the signing algorithm, cannot read the signature at all, does not hold the root certificate, or has no revocation data (Windows XP and an offline Windows 7 among them) cannot form an opinion and KiTTY++ starts normally there. So does a machine whose own policy distrusts the certificate: that reveals something about the machine, not about the file. Nothing is fetched from the network for this and the Windows version is never consulted: the check puts the question to Windows and acts on the answer. Self-compiled builds carry no signature and no check.

Where Authenticode cannot judge, **every release file, 32-bit and 64-bit,** has a third check that needs no Windows crypto at all. Every shipped program carries a stamp: the SHA-256 of the file as it was released, signed with an Ed25519 key. All eight (`kitty.exe`, `kitty_portable.exe`, `klink.exe`, `kscp.exe`, `ksftp.exe`, `kageant.exe`, `kittygen.exe`, `kittygen-cli.exe`) verify it at every start with KiTTY++'s own SHA-256 and Ed25519 code, which runs on Windows XP as it does anywhere else. The position of the stamp depends on the file: normally in its own PE section and appended to the PE overlay for the two UPX-compressed 64-bit files, because packing does not keep the section. Both are read by the same routine and Authenticode seals either. A file that no longer matches refuses to start with one message stating the finding (event 900 in the Windows Event Log (Application log, source KiTTY++)):

    Integrity check failed: this program file was changed after its release. Found: modified

`modified` is a file whose bytes differ from the stamp. `bad stamp` is a stamp whose signature is not the publisher's (an edited file whose hash somebody recomputed lands here: the stamp cannot be made again without the private key). `no stamp` is a release file that was never stamped. `truncated` is a file shorter than what was stamped. A new key pair is generated for every release and the private key is destroyed once the files are stamped, so no long-lived secret exists and no stamp works across releases. When the check itself cannot run (the program cannot read its own file), a program with a visible window starts anyway. One without a visible window (no desktop, or `kitty.exe` started hidden) refuses with `cannot check`, in the Windows Event Log (Application log, source KiTTY++) only. Like the two checks before it, this is a nuisance bar and not a security boundary: removing the check code yields a working file, but a new removal is needed per release. Self-compiled builds carry no stamp and no check.

(no screenshot)

### The application notification

One note for the whole installation, shown to every user who starts KiTTY++: a house rule, a maintenance window, a reminder that this PC reaches production.

It appears in the small notice window near the clock, raised by the first window each KiTTY++ process opens: the terminal, the launcher or the configuration window. It never takes the focus and has no timeout. It stays until it is clicked, so it can be read at any time and does not block the session. Only one copy is on the desktop at a time, so half a dozen KiTTY++ windows opened together do not stack up half a dozen notices.

It also survives the traffic around it. Another notice from the same process (an update is available, the saved-session list shows an older KiTTY++'s sessions, the answering agent is not one KiTTY++ recognises) takes the screen for its few seconds and then hands it back. The note is then there again, still waiting to be clicked.

*"Show once while the launcher runs"* changes the meaning of a click. Off, a click only removes the note from this desktop and the next KiTTY++ started shows it again. On, a click records that the note has been read. The process that clicked remembers it and so does the session launcher when one is running, so nothing shows that note again while either is running. Editing the note makes it a different note, which is shown again.

Earlier versions kept the same note in the registry and displayed it in a message box at every start, which had to be clicked away before anything happened. That value is still the note, so an installed KiTTY++ keeps it.

**How to enable:** **Application > Security > Application Notification**, *"Notification:"*. Empty displays nothing. Stored per installation (`[KiTTY] notes` in `kitty.ini`, one line with `\n` for a line break. `notesonce` is the checkbox), not per session.

(no screenshot)

### Where the helper programs live

KiTTY++ drives programs it does not contain: **WinSCP** or **FileZilla** for a graphical file transfer of the current session (`WinSCPPath`, `FileZillaPath` in `kitty.ini`, offered in the Tools menu only while the executable exists), **kscp** for uploads and *Get file* and **rz** / **sz** for ZModem transfers inside the terminal.

Their install location is a property of the PC, not of a connection: the same session opened on two machines should not need two different paths. The paths therefore live in `kitty.ini` and are shared by every session. The settings that *are* per session (which protocol and port each tool uses, where downloads go) stay on the session's own panels.

**Helper programs are checked before they receive the session's login.** `kscp.exe` and `klink.exe` beside `kitty.exe` start only as the KiTTY++ programs of this release. Another kscp, PuTTY's pscp, rz and sz start at once when they carry the KiTTY++ signature. Windows' own programs (such as `wsl.exe` for ZModem through WSL) start at once when a Windows catalog lists them. Otherwise a box shows the file and its signer the first time. Yes remembers that exact file (`[TrustedHelpers]`). A file with a broken signature is not started. A helper refused, allowed or declined is event 906 in the Windows Event Log (Application log, source KiTTY++).

**Environment variables in paths.** Every file and folder setting (the helper paths above, the download and upload folders, `sav=` and a session's log file, key file, background image or bell sound) may contain Windows environment variables such as `%OneDrive%` or `%USERPROFILE%`: `%OneDrive%\Kitty-Logs\&H.log` logs to OneDrive on every PC. The variable is resolved when the file is used. The setting keeps it as typed and an unknown `%name%` stays as written (cyd01/KiTTY#472).

**How to enable:** **Application > KiTTY++ Settings > Transfers & Tools**, then the WinSCP, FileZilla and ZModem leaves under it. The file destination and whether the far end may start a transfer are per session: **Connection > File-Transfer-Settings** (local download folder, "Always open Save Dialog", permission for transfers started by the far end). **Tools > Get File (kscp)...** fetches a remote file into that folder. A path on the clipboard is checked and filled in.

**FileZilla and the password.** FileZilla cannot read a password from a private file the way WinSCP does, so the session's **Connection > SSH > FileZilla** panel offers the choice: *Ask in FileZilla* (default. FileZilla prompts for it) or *Temporary configuration* (the password in FileZilla's own base64 form). Either way FileZilla starts on one predefined site in a private temporary file: user, host, port and the folder to open, so a user name with `@` or `\` reaches FileZilla as it is. KiTTY++ deletes the file as soon as FileZilla has read it, at the latest after a minute. The site entry also carries the session's key file, from **Start FileZilla** and from the launcher's **Open in FileZilla**. FileZilla prompts for the key's passphrase itself. When no site entry can be written (no temporary folder, or the write fails), FileZilla gets the address only and prompts for the password. The Terminal Window's Event Log records it. A session saved with the former *Command line* choice gets the temporary configuration. The preferred way is an SSH key served by the agent, which needs no password at all.

(no screenshot)

### A note on a session

A saved session can carry a free-text note: the purpose of the machine, its owner, the change ticket behind the connection. This replaces a separate file beside the session list.

It is stored with the session like any other setting, so it travels through **Export all / Import all** and survives a rename. It is never sent to the host.

**Links in the comment open with a click.** The Session panel shows the selected session's comment in the box under the session list. Web addresses (`http://`, `https://`, `ftp://`, `www.`), `file://` links and UNC paths (`\\server\share\...`) are underlined there and open with a click in the program Windows has registered for them: a wiki page in the browser, a document in its program, a folder in Explorer. A path with blanks goes in double quotes or angle brackets: `"\\srv\docs\my runbook.pdf"`. Enter opens the first link. The right-click menu copies a link or the comment in full. A long comment scrolls.

**How to enable:** **Comment** at the foot of the configuration tree.

(no screenshot)

### The configuration window remembers its state

Eight behaviours of the configuration window itself:

- **The title shows the program.** The configuration window is titled
  "KiTTY++ Configuration" (Change Settings: "KiTTY++ Reconfiguration"). A
  renamed class (`KiClassName`) keeps its own name in the title.
- **It opens at its last place, for each monitor layout** and always fully
  on a screen. Its size is the last dragged size (`[ConfigBox]
  windowwidth` / `windowheight`). The same memory serves Manage Sessions,
  kageant's key list, the agent log and the About boxes. A portable copy
  keeps it in `kitty_windowpos.ini` beside the exe.

- **The Category tree keeps its folds.** Any category folded closed or
  open stays that way the next time the window opens, whatever the
  `categoryexpand` default sets. Putting it back to the default forgets it.
- **The loaded session's name is always in sight**, right-aligned in the
  title strip above the panel, so the session the displayed settings belong to is visible on every panel of the tree.
- **Help never answers with a beep.** The context-help click (the `?` in the
  title bar) on a spot with no topic of its own opens the manual at the
  current panel's topic instead. The help window opens as an ordinary window,
  not pinned in front of the configuration box, so the two sit side by side.
- **Named proxy pre-sets load from the Proxy panel itself:** a chooser and a
  Load button at the foot of **Connection > Proxy**, replacing the separate
  picker window.
- **SUPDUP and Rlogin can leave the tree.** Clear **Display SUPDUP** or
  **Display Rlogin** under Application > Config Window > Tree Navigation
  (`[ConfigBox] supdup=no` / `rlogin=no`) and that Connection panel is no
  longer listed, except while the session in the box uses the protocol, so
  such a session stays editable.
- **Delete requires a confirmation.** The Delete button, the list's Delete
  menu item and the Del key share one question. Application > Config
  Window > Session Panel > "Require confirmation before deleting a session"
  (`[ConfigBox] confirmdelete`, on by default) turns it off.

(no screenshot)

### The KiTTY++ Settings tree

Every setting of the program itself (not of a session) now has a panel
under **Application > KiTTY++ Settings**. *Storage & Backup* holds where
settings are kept and how many backups are held. Its *KiTTY.ini* leaf shows the
configuration file read-only, follows it on disk, offers the shipped
kitty.ini.example beside it for copying and hands editing to the configured
editor with a warning. *Appearance* holds the colour theme, the shared window
position and the icon library. Keys and mouse have a *Shortcuts* leaf.
*Automation* holds typing automation and broadcast. *Terminal* holds the title
bar, the renderer, the frame pacing and the feature switches, with a *Font
Fallback* leaf for characters the terminal font lacks and a *Printing* leaf.
*Reconnect & Prompts* holds the auto-reconnect master switch and in-line
confirmations. *Transfers & Tools* (with *WinSCP* and *ZModem*) holds the
file-transfer helpers. Then follow the *Launcher* and *System*. Each leaf states where its values are kept. Every change is saved
immediately and the footer line on each panel states that. Before
this, most of these could only be changed by editing `kitty.ini` or the
registry by hand.

**System** shows which program Windows hands `telnet://`, `ssh://`, `kitty://`,
`putty://` links and `.ktx` session files to: this KiTTY++, another KiTTY, some
other program, or nobody. It offers three buttons that each require a confirmation before
writing: register this program, register and take over entries other programs
own (each backed up to a `.reg` file first) and unregister. They do what
`-sshhandler` and `-fileassoc` do from the command line. A checkbox, *Add this
folder to the user PATH (klink, kscp, ksftp)*, makes `klink`, `kscp`, `ksftp`
and the other tools callable by name from any newly opened shell. The folder on
the machine PATH (the system installer): checked and greyed out, *On the
machine PATH (KiTTY++ installer).*

(no screenshot)

### Group Policy: centrally managed settings

An administrator can manage the global settings of KiTTY++ and kageant for
a computer or a user under `Software\Policies\kapper.net\KiTTY++`: with the
Administrative Template `windows/policy/kittypp.admx` (the Group Policy
editors, Intune), or with plain registry values. A mandatory policy greys
out its control, with a note that the administrator set it. Commands that
would change it are rejected. The `Recommended` subkey holds recommended
policies: defaults the user can override. They apply while the user has not
set a value. The settings store itself (`savemode`, `readonly`,
`KiClassName`) can be enforced the same way.

Installing the template, deploying it in a domain or with Intune, setting the
values from a script and what users see: [docs/GROUP-POLICY.md](docs/GROUP-POLICY.md).

![Application > Security, the Hardening group set by policy](docs/features/img/policy_held_security.png)

### A portable copy and the way back into the registry

**Application > Migration > KiTTY++ Storage** moves a whole store between the
registry and a folder. **Make a portable copy** writes `kitty.exe` with its
companion programs, a `kitty.ini` holding every setting plus `savemode=dir`,
and the sessions, named proxies and host keys into a chosen folder. The
saved passwords are protected again for the copy, either under a chosen master
password (required once per start. The copy works wherever the folder goes) or for
this PC only. Run `kitty.exe` from that folder and it uses those files and
never the registry: on a stick, in a synced folder, on another PC. The
registry stays as it is. **Take a folder store into this registry** does the
reverse, as a merge: what the folder holds replaces the registry's version,
what it does not hold stays. From the command line: `-portablecopy <dir>` and
`-takefolder <dir>`, with `-bundlepwfile` / `-bundlethispc` for the password
choice.

(no screenshot)

### A session note at login

The **Comment** a session carries (Session > Comment) can be printed into the
terminal once the login has succeeded, framed as a *KiTTY++ session note*:
the purpose of the machine, its owner, what to remember before typing. The
checkbox *Notify the user at login* on the Comment panel is on by default.
Untick it for a session whose note is private to its owner.

(no screenshot)

## Bonus

### Hidden text editor

KiTTY++ includes a small built-in text editor tied to the terminal window. It is a scratch area to compose or paste text before sending it to the running session, for example multi-line commands or notes. Text written in the editor can be sent directly to the active session.

**How to enable:** Use terminal **Tools > Open mNotepad**, or press **Shift+F2** to open the built-in editor (**Ctrl+Shift+F2** opens it pre-filled with the clipboard). Use **Send (F12)**, **Ctrl+Enter**, or the editor's **Send** menu item to send text to the parent KiTTY++ session. If text is selected, the selection is sent. Otherwise mNotepad sends the current line/block according to the delimiter selected in its **Delimiter** menu. The editor font is DPI-scaled on high-DPI displays.

(no screenshot)

---

## Differences vs classic KiTTY: retired and revived kitty.ini settings

A settings audit of this 0.84-based port found a number of classic kitty.ini keys
that were still parsed but had lost their effect (their consumer was never
forward-ported, was superseded, or never worked upstream either). Instead of
letting them silently pretend to work, each was either removed entirely or
brought back as a working feature.

**Retired settings.** If a key listed below matters to a workflow,
[open an issue](https://github.com/hknet/KiTTY/issues). Several keys were
revived on request exactly that way. Where feasible, the wiring of a requested
feature is restored too.

**Revived: these keys work again, properly wired (some for the first time in
the port):**

- `[ConfigBox] dblclick=start`: a double-click on a saved session acts like the
  Start button. The session starts in a new window and the config box stays
  open (`open`, the default, keeps stock behaviour). Enter in the session list
  or in the name field: the same action. Default button: Start (`open`: Open).
- `[ConfigBox] noexit=yes`: closing a window that ran a connected session
  reopens the configuration box, back at the session picker. Fixed
  vs classic: a window that never connected (e.g. a cancelled config box) exits
  normally and nothing respawns during system shutdown.
- `[KiTTY] scriptmode=no`: master off-switch for the RuTTY script engine (the
  session auto-script and the "Run script file" menu entry).
- `[KiTTY] scriptbridge=no|inbound|prompt`: other programs drive the script
  engine over `WM_COPYDATA` (see Script bridge above), default `no`.
- `[KiTTY] size=yes`: appends the live terminal size `[cols x rows]` to the
  window title, updated on every resize, on a maximised window too.
- `[KiTTY] wintitle`: KiTTY's title decorations, reimplemented safely: the
  size suffix plus the `(PROTECTED)`, `(ONTOP)`, `(BROADCAST)` and `(RESTRICTED)` status markers and a program's reported status (`(45%)`, `(working)`, `(blocked)`, `(failed)`, `(done)`), refreshed live
  when the state changes. `wintitle=no` gives plain stock titles. **Security
  note:** in classic KiTTY this same title machinery also *parsed* titles for
  `__xy` remote commands. That channel stays removed. Decoration here is
  strictly one-way output.
- `[KiTTY] autostoresshkey`: revived with a narrower meaning. Classic KiTTY
  answered Yes to the changed-key question too, so a changed host key was
  replaced without notice. In KiTTY++ it stores only an unknown key and never
  accepts a changed one (see *Accept new host keys*).

**Removed: ignored if present in an old kitty.ini:**

- `[KiTTY] CtHelperPath`: the Cygwin helper (cthelper) it pointed at was
  never part of this port's build and nothing started it. The setting and
  the sources were removed in 0.85.1.8. A Cygwin shell inside KiTTY++ uses
  the cygtermd local-proxy route described above.
- `[KiTTY] adb`, `capslock`, `maxblinkingtime`, `paste`,
  `PlinkPath`, `KiPP`: read-but-dead in all 0.84.x builds. The features they
  once toggled either no longer exist or no longer consult them (ADB support is
  always available).
- `[KiTTY] localcmd`, `localunsecurecmd`: the `__xy` remote metacommand
  dispatcher they gated was removed for security (remote command-injection
  surface, cf. CVE-2024-23749). Without it, the switches were a booby trap.
- `[ConfigBox] default`, `left`, `top`: dead getters. `left`/`top` are
  superseded by the automatic config-box position memory.
- `[Agent] scrumble`: the classic key shuffle was never functional in any
  KiTTY release (its shuffle table was never built at runtime), so there is
  nothing to restore. `askconfirmation` and `messageonkeyusage` were revived
  with full (and portable) wiring on request (hknet/KiTTY#14). See the
  *Private-key usage confirmation* section.
- `[PuTTY] keys`: the KiTTY→PuTTY registry replication it triggered had no
  remaining caller.
- `[KiTTY] browsedirectory`: retired in 0.85.1.16. A folder store keeps every
  session at its folder path whatever its value. Read and ignored.
- `[KiTTY] psnotify`: retired in 0.85.1.16. Program status notices (OSC 7501)
  follow the session's Terminal > Notifications, as OSC 9, 777 and 99 do.
- `putty.ini`: no program reads it any more (0.85.1.16). A putty.ini with a
  `[KiTTY]` section beside kitty.exe and no kitty.ini is copied into kitty.ini once.

**A kitty.ini written by hand** with a section or a setting twice is merged
once at start. Classic KiTTY used a setting's last value. Windows' ini
functions (which KiTTY++ now reads through) take the first. The later parts
of a section join the first, a setting keeps one line with its last value,
comments stay and the file as it was is kept beside it (`kitty.ini.<date>.bak`).

Everything else in `docs/examples/kitty.ini.example` is verified as honoured.

---

## Credits

KiTTY was developed by **Cyril Dupont** ([cyd01/KiTTY](https://github.com/cyd01/KiTTY/)),
based on **PuTTY** by **Simon Tatham** and contributors. Several features integrate
third-party patches (RuTTY, the covidimus background-image patch, Patrick Cernko's
key-confirmation patch, LePuTTY ZModem and others), credited in their sections above.
This 0.85-based port preserves those features on a current PuTTY base.
