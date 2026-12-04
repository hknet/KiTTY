# KiTTY++ features

KiTTY++ is a fork of [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/),
Simon Tatham's telnet/SSH client for Windows. On top of everything PuTTY does,
KiTTY++ adds a large set of convenience and automation features. This page documents
the features that are built into this 0.85-based port, grouped the same way as the
original [KiTTY website](https://github.com/cyd01/KiTTY/) by Cyril Dupont.

Each entry includes a short description, how to turn it on, and a screenshot where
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
  - [kageant — Windows OpenSSH agent integration](#kageant--windows-openssh-agent-integration)
  - [Windows Hello protected keys](#windows-hello-protected-keys)
  - [kageant — forwarding to other SSH agents](#kageant--forwarding-to-other-ssh-agents)
  - [kageant — load keys on startup](#kageant--load-keys-on-startup)
  - [kageant — reorder loaded keys](#kageant--reorder-loaded-keys)
  - [kageant — lock the agent](#kageant--lock-the-agent)
  - [kageant — destination of a key use](#kageant--destination-of-a-key-use)
  - [kageant — FIDO security keys](#kageant--fido-security-keys)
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
  - [Warning when an unverified agent serves your keys](#warning-when-an-unverified-agent-serves-your-keys)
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
  - [When this Windows Version is too old for something](#when-this-windows-version-is-too-old-for-something)
  - [A crash leaves a note worth attaching to a bug report](#a-crash-leaves-a-note-worth-attaching-to-a-bug-report)
  - [A 32-bit build](#a-32-bit-build)
  - [The programs refuse to start under a foreign name](#the-programs-refuse-to-start-under-a-foreign-name)
  - [The application notification](#the-application-notification)
  - [Where the helper programs live](#where-the-helper-programs-live)
  - [A note on a session](#a-note-on-a-session)
  - [The configuration window remembers how you use it](#the-configuration-window-remembers-how-you-use-it)
  - [The KiTTY++ Settings tree](#the-kitty-settings-tree)
  - [Group Policy: centrally managed settings](#group-policy-centrally-managed-settings)
  - [A portable copy, and back into the registry](#a-portable-copy-and-back-into-the-registry)
  - [A session note at login](#a-session-note-at-login)
- **Bonus**
  - [Hidden text editor](#hidden-text-editor)
- [Differences vs classic KiTTY: retired and revived kitty.ini settings](#differences-vs-classic-kitty-retired-and-revived-kittyini-settings)
- [Credits](#credits)

---

## Most requested features

### Sessions filter (folders)

If you manage a large number of saved sessions, KiTTY++ lets you organize them into folders, for example one folder per machine, per environment, or per type of application. A dropdown in the Session panel lets you pick a folder so the saved-session list shows only the sessions it contains, making a long list far easier to navigate. You can also filter the visible list as you type in the Saved Sessions field; prefix and token matches are ranked before substring matches, and folder names are shown in brackets while searching. The root list shows every session, so there each one that lives in a folder is marked with it in brackets; sessions in no folder are left unmarked.

**How to enable:** Automatic in KiTTY++ mode: the Session panel shows a **Folder** dropdown that filters the saved-session list to one folder, plus New folder / Delete folder controls. To create a folder, pick the **`<new folder...>`** entry at the top of the dropdown, type the name, and click *New folder*. To rename a folder, select it, type the new name over it, and click *Rename* — the button renames itself. The sessions in it move with it. Deleting a folder that holds sessions puts up the question where they go - the root (preselected) or any other folder - rather than deleting them. Sessions that are in no folder live in the root list, shown as **All sessions (root)** — that is not a folder and cannot be deleted, but you can rename what it is called: select it, type your own name over the label, and the button changes to *Rename* to confirm what will happen. Typing the built-in name back restores it. The new name is cosmetic, so no session or setting is moved or changed by it (it is stored as `RootFolderLabel`, in the registry or in kitty.ini's `[KiTTY]` section depending on your save mode). To search within the active folder filter, type in the Saved Sessions field; Up/Down moves into the filtered list and Enter loads or starts the highlighted visible session. Press **Ctrl+F** anywhere in the config window — from any settings panel, or right after starting a session with Enter — to jump back to the Session panel with the search field focused and its content selected, so just typing starts a new search. **Ctrl+G** does the same but searches *everywhere*: it first drops the folder filter back to the root list, so the search covers every saved session instead of only the selected folder. Nothing is loaded, moved or re-filed by it — only the folder filter changes. The two buttons differ in where the session opens: clicking **Open** opens the chosen session in the current window (the config box closes), while **Start** — like pressing Enter — starts it in a new window and keeps the config box open for launching the next one. If you prefer the classic behaviour where typing never narrows the list, set `filter=no` in the kitty.ini `[ConfigBox]` section.

<img src="docs/features/img/session_list_classic.png" width="585" height="432" alt="Sessions filter (folders): the folder dropdown on Production\Web, with web02 loaded">

*See also: [How session folders work (PDF)](docs/features/kitty-folders_list_feature.pdf)*

**Browsing folders as rows instead of using the dropdown (optional).** Set
`foldernavigation=yes` in the `[ConfigBox]` section of kitty.ini and folders
become **rows of the saved-session list** rather than entries in a dropdown, the
way a file manager shows directories. The dropdown disappears, since two ways to
change folder in one window is one too many.

In this mode the list shows the folders of the current level first, drawn as
`work/`, then the sessions. Double-click a folder row or press Enter on it to
step inside; the `..` row at the top goes up one level. Folders nest (see
*Folders are paths, and they nest* below). The root itself lists only the sessions that are in
no folder — the rest are reached through their folder — which is the difference
you will notice first, because the classic root list shows everything and marks
the filed ones in brackets.

<img src="docs/features/img/session_list_rows.png" width="585" height="432" alt="Folder navigation mode: the root lists its folders as rows, then the sessions in no folder">

- **Create a folder:** type the name in the session-name box and press
  **New folder**, which sits beside *Save*. No arming step, and creating a
  folder steps into it.
- **Rename a folder:** select its row. Its name appears in the session-name box
  and the *Save* button relabels itself to **Rename**; type the new name over it
  and press the button. Every session in the folder moves with it. Selecting
  anything else, stepping in or out, or pressing Ctrl+F/Ctrl+G ends the rename
  and the button returns to *Save*.
- **Delete a folder:** *Del folder* acts on the folder you are inside. When it
  holds sessions, it puts up the question where they go (the root preselected);
  the sessions themselves are kept, and subfolders keep their place below the
  destination.
- **Search across folders:** the root list here holds only the sessions that are
  in no folder, so
  **Ctrl+G** matters more than in the classic mode — it searches every folder
  and marks each result with the folder it lives in, `beta [work]`.
- **Right click, F2, Del, Backspace:** a right click on a row offers what the
  panel can do with it - a session *Load*, *Rename...*, *Delete*; a folder row
  *Open*, *Rename...*, *Delete* (that folder, not the one you are in); `..`
  *Open*. F2 renames and Del deletes the selected row the same way - a
  session's Delete requests confirmation first, as in Explorer, and so does
  the **Delete** button beside the list (Application > Config Window >
  Session Panel > *Require confirmation before deleting a session* turns
  that off) - and
  Backspace goes up one level. The menu, F2 and Del work in the classic mode too.

**Session files KiTTY++ cannot use are marked red.** A session name is an ANSI
string, so a folder-store file named outside the Windows code page (in
Cyrillic, for example, on a Western Windows) is listed in red with `?` for what
does not fit; its tooltip states that it needs renaming. Its right-click menu offers
*Show in Explorer* and *Rename...*, which renames the file in place - the box
shows the file's real name - to a name in ANSI characters. A folder named that
way is a red row too (`??????/`): its sessions cannot be reached until it is
renamed the same way.

Two files can also stand for one session name: an old KiTTY file
`srv%20(web).ktx` beside `srv (web).ktx`. One rule decides which file the name
means - for the list, opening, saving and kageant alike: an older layout
while one exists, else the file under today's spelling, else the first by
name. The other
file is a red row under its real file name ("Two files for one session name:
this one cannot be opened until it is renamed"), with *Show in Explorer* and
*Rename...*, which renames that file to a session name not in use yet. A
terminal opened for such a session reports this in a yellow NOTE line at its top
and in the Terminal Window's Event Log, with the file it opened and the other
one.

Turning the setting off puts the classic dropdown back exactly as it was, with
every session where it was: the setting changes how you look at the folders,
not where the sessions are stored. The setting is off by default.

**Folders are paths, and they nest.** A session's name is its folder path plus
its name, `Linux\web\srv01`, in both stores: the registry keeps one key per
session, the folder store a file in nested folders
(`Sessions\Linux\web\srv01`), which suits a session folder kept in Git. The
same name can exist in two folders. Inside a folder its subfolders are rows,
`..` goes up one level, and *New folder* creates the folder where you stand -
inside `network` it creates `network\test`. A name typed and saved while you
stand in a folder is saved in that folder. Renaming or deleting a folder moves
its subfolders with it, keeping their place below the new one; a session that
moves keeps its saved password, its jump list entry and its launcher entry, and
sessions that use it as SSH jump host are updated and listed afterwards. A
session's `Folder=` value is still written, matching the path; when the two
disagree, the path wins and the next save corrects the value. Sessions filed by
their `Folder=` value only (saved by an older version) keep working by their
bare name. A registry session whose name contains `\` is a session in a
folder: `DOMAIN\user` or `prod\db01` saved by an earlier version is read as the
session `user` in folder `DOMAIN` (`db01` in `prod`); it lists inside that
folder, its `Folder=` value is ignored and corrected on the next save, and
`-load DOMAIN\user` still loads it.

`-load Linux\web\srv01` loads by path in both stores, in kitty.exe and in klink, kscp and
ksftp alike; so do `@name`, a `kitty://Linux/web/srv01` link and an SSH jump host field. A
bare name - `-load srv01` - loads the one session of that name. When several
folders hold one, `-load` stops with an error that lists them and exits with
code 1, and a jump host fails the connection; neither guesses, and the name is
never looked up as a host name.

**Folder store: only session files are listed.** A file counts as a session
when it holds a `HostName` or `Protocol` setting, in either file format
(`Key=value` or classic `Key\value\`). Dot-files and dot-folders (`.git`,
`.gitignore`) are never looked at, so a README or a log beside the sessions
stays out of the list. Session file names are escaped per folder level: `:`
and the other characters Windows refuses, a leading dot, a trailing dot or
space, and device names such as `CON` or `COM1` are written as `%xx`.
A file named with another escape - old KiTTY's or PuTTY's `%20` for a
space, a `%` typed by hand - is listed under its decoded name, opened under
it and saved in place under its old file name.
`[KiTTY] fileextension` - old KiTTY's key, read the same way - adds an ending
such as `.ktx` to every session file, which keeps them apart from other files
in the folder (Application > KiTTY++ Settings > Storage & Backup, *Session
File Extension*; none by default, as in old KiTTY, `.ktx` in a new store); the list shows the names without it, a file without it is still
listed and gets it on its next save, and changing it offers to rename the
existing files once. It is also the file type registered for double-clicked
session files. For tools that generate a session folder themselves,
[docs/SESSION-FOLDERS.md](docs/SESSION-FOLDERS.md) has the layout, the name
escaping, the file format and the registry counterpart.

**Folder store: the host-key folder can be set, and classic KiTTY's
putty.conf is taken over.** Storage & Backup, group "This KiTTY++", has a
**Host Keys Folder** field with a folder picker (`[KiTTY] sshhostkeys`; in the
registry store it shows the registry key, read-only). Below it, **Host Key
File Extension** (`hostkeyextension`, old KiTTY's key too; none by default, `.khk` in a new store with no host keys yet)
adds an ending such as `.khk` to host-key file names: its Apply renames the
existing host-key files at once. Either ending changed in kitty.ini by hand is
offered as a rename at the next start of the configuration window, one
question for both (after No, host keys under an old ending are not read); one
arriving later without it is renamed when its host is first
used, and where both names exist the one with the ending is read. A
putty.conf's `Sessions`, `sessionsuffix`, `SshHostKeys` and `keysuffix` are
copied into kitty.ini once (as `sessions`, `fileextension`, `sshhostkeys` and
`hostkeyextension`) and kitty.ini rules from then on; putty.conf itself is left
as it is. 0.85.1.13 stored the endings as `sessionsuffix` / `keysuffix` in
kitty.ini: they are copied over the same way and removed.

**Folder store: owner-only access rights.** A folder or file KiTTY++
creates in a folder store outside the user profile gets access for the user,
SYSTEM and Administrators only. A share on a Windows server's NTFS takes them
too. On FAT or a share without access rights a notice and event 904 report
that the rights are not set. On an NTFS USB stick they only keep out other
users of the same PC, not someone who holds the stick.

**Manage Sessions.** *Manage...* (under *Del folder*, beside the comment
field; at the list's foot when the list is tall enough) and Application >
Migration > *Manage Sessions...* open a window of its own: the folder tree on
the left, *Folder root* at its top, and the selected folder's sessions
on the right, with no buttons along its foot. It opens where it was left and at the size it was given, for
each monitor layout, and always fully on a screen. Ctrl+click picks single sessions, Shift+click a range, Ctrl+A the
whole folder. *Move to...* offers the destination in a tree; dragging the
selection onto a folder of the tree does the same. As in Explorer, F2 renames
the selected session (in the list) or folder (in the tree) and Del deletes it,
after a confirmation; Esc closes the window. Every move is one step that carries the saved password, the jump list and
launcher entries, and the sessions that use a moved one as SSH jump host,
which are listed afterwards. A name that already exists at the destination
moves nothing; the box lists the clashes. The window does not hold up the
configuration window, and it reads the store again when you come back to it
after a change made there.

While dragging, the pointer carries the session's name (or "3 sessions"), the
folder it would land in is highlighted, a closed folder opens after a short
hover so you can drop into a subfolder, and the tree scrolls at its edges; Esc
ends the drag. A folder can be dragged too - into another folder, or onto
*Folder root* - and moves with everything in it after a confirmation.
A right click on the sessions offers *Start Sessions* (each in its own
terminal), *Edit...* (one session: loaded into the configuration window it
was opened from), *Move to...*, *Copy to...* (a copy in another folder, numbered
`-1`, `-2` when the name is taken there), *Rename...*, *Clone* (a copy in the
same folder named `name-1`, `name-2`, ...), *Delete* (with a confirmation) and
*Select All*; a right click on the tree offers *New folder...*, *Rename...*
and *Delete*. Sessions filed by their Folder value only move to their folder path with Application > Migration > *Session Folder Alignment...*. `kitty.exe -manage` opens Manage Sessions alone, without a configuration window behind it; its *Edit...* opens the configuration window in the same process on the selected session, where *Open* starts the session in a new process and *Close* goes back to Manage Sessions. The launcher can open it on a double click of its tray icon (Application > KiTTY++ Settings > Launcher). Tab into the list shows the focus on its first session at once;
an empty folder's list reads "No sessions in this folder". Enter starts the
selected sessions, a double click the one clicked; Enter in the tree goes to
the folder's first session.

**Session tags** (hknet/KiTTY#60). A tag is the name of a group of sessions that are
started together, such as `lab` or `switches`, whatever folders they are in;
a session can carry any number of tags (`Tags=lab,switches`). Session > Startup
> *Session Tags* lists the session's tags, each in a colour of its own, with
*Remove* (or Del); *New tag:* offers every tag already in use, and *Add* or
Enter puts one on. In Manage Sessions *Tag Editor...* shows the tag pane beside
the list (the window widens by it, and remembers it): every session carrying
the tag chosen in *Tag:*. *Launch* starts them all, from ten
sessions on after a confirmation. Sessions dragged from the list onto it take
the tag. Del or *Remove from Tag* takes it off, after a confirmation. The
window reopens on the last tag.

<img src="docs/features/img/manage_sessions.png" width="728" height="268" alt="Manage Sessions">

**A manual order.** A folder or a session dragged between two rows keeps that place: the line between the rows shows where it lands, a pin marks every row with a place of its own, and *Reset Order* in a folder's right-click menu forgets the places of that level. The configuration window, the terminal's Saved Sessions menu, the launcher and kageant show the same order. The folder store keeps it in a `.kittyorder` file per folder, a text format a tool can write: [docs/SESSION-FOLDERS.md](docs/SESSION-FOLDERS.md).

**Session icons** (hknet/KiTTY#62). With *Show session icons in KiTTY++* on Application > KiTTY++ Settings > Appearance (`[KiTTY] sessionicons=yes`, off by default) the launcher's session menu, Manage Sessions and the Session panel's list show each session's icon in front of its name: the icon its terminal window shows (Window > Title & Icon), the default icon when the session sets none. In dark mode a file `<name>.dark.ico` beside the session's `<name>.ico` is shown instead, when it exists. Without one the icon stays as it is. In Manage Sessions the pin of a session with a place of its own then follows its name, as in the folder tree. Screen readers read the names as before: the icons are pictures beside the text. The numbered icons (Window > Title & Icon, 2-52; 0 and 1 are the default) come from `kitty++.icl` beside `kitty.exe`: symbols for servers, databases, clouds, firewalls, consoles and more on coloured tiles, computers in seven colours (3-9) and the digits 0-9 (41-50), drawn from Microsoft's Fluent UI System Icons (MIT). 51 and 52 are two earlier designs of the program icon. **Choose...** beside the number shows them with their numbers. The *External icon file* also takes an icon library (`.dll`, `.icl`, `.exe`): the number picks the icon in it. **Choose...** then shows that file's icons. Windows XP shows no icons in the launcher's menu.

**Arrange.** Sessions saved by an older version are filed by their `Folder=`
value and keyed by their bare name. *Arrange...* moves each of them to its
folder path (`srv01` with `Folder=Linux\web` becomes `Linux\web\srv01`), with
the same carrying-along as a move. The registry store is backed up first; in a
folder store the files move into subfolders of Sessions, which a Git user sees
as one commit of moves. A session whose folder path another session already
has (the list shows two sessions of one name in one folder) stays as it is;
the others move, and the result lists the taken paths. When the configuration window opens on a store with
such a clash, *Arrange now* / *Later* is offered once; after *Later* the box
states that Arrange is in Manage Sessions. Without a clash there is no offer.

**Deleting a folder that holds sessions** puts up the question where they go: a droplist with
*All sessions (root)* preselected, or any other folder. Subfolders move along
and keep their place below the destination. A name already taken there stops
the delete before anything moves and lists the clashes, so another folder can
be chosen. An empty folder is deleted without a question.

**Folders in the menus.** A terminal's **Saved Sessions** menu (the window's
system menu, or right-click on the title bar) groups sessions into a submenu per
folder, with the root-level sessions below them; the tray launcher's menu has always
done the same. This is independent of `foldernavigation` — the menus group
either way.

**kageant's Saved Sessions.** The kageant tray menu's **Saved Sessions** has
the same submenu per folder, nested as the folder tree, sorted by name with
numbers in order (`k8` before `k78`). It reads the store kitty.exe uses — the
session folder when kitty.ini sets `savemode=dir` (`sessions=` and
`fileextension=` included), the registry otherwise — and starts the chosen
session by its full path (`Linux\web\srv01`). It lists up to 3584 sessions.

### Quick connect (type a host instead of picking a session)

The configuration box opens with the session you used last, which is what you want if you work from a list of saved sessions. If you connect by typing an address — a room full of switches, a lab, anything not worth saving — that is the wrong starting point every time: the settings that arrive belong to whichever host you happened to visit last, and the only way back to a known state is to load *Default Settings* by hand before each connection.

Quick connect starts from **Default Settings** instead, with the cursor already in *Host Name (or IP address)* and its contents selected, so an address can be typed over whatever is there and opened with Enter.

**How to enable:** load **Default Settings** once. KiTTY++ remembers it like any other session, recognises it at the next start, and stays in quick connect until you load a different session — so it is a mode you leave by loading something, not one you have to switch back and forth. Typing an address into an unsaved session records nothing, so the mode survives connecting. To work that way permanently, put `loadlastsession=no` in the `[ConfigBox]` section of your `kitty.ini`; see [docs/KITTY-INI.md](docs/KITTY-INI.md). `kitty.exe -quickconnect` opens the configuration box on Default Settings, ready for a host; kageant's tray menu entry **Quick Connect**, the Start menu entry **KiTTY++ Quick-Connect** and the launcher's tray icon double-click (when **Application > KiTTY++ Settings > Launcher > Tray icon double-click opens:** is *Quick Connect*) do the same. For a serial line see [Serial lines: speed, port, Find speed](#serial-lines-speed-port-find-speed) (Quick Connect Serial).

Where the saved-session list shows **Default Settings** is set on **Application > Config Window > Session Panel > Show "Default Settings":** — *always* (the default), *never*, or *only in root*, at the top level of the list and not inside folders (`[ConfigBox] defaultsettings=yes|no|root`). Hidden, the entry still exists as the template every new session starts from. **Reset Default Settings** on the same panel rewrites it with the KiTTY++ defaults after a confirmation; whatever was set there is lost, so load it first and save it under another name to keep it. Saved sessions do not change.

(no screenshot)

### Portability

By default KiTTY++ stores its configuration in the Windows registry. In **portable mode** it instead keeps normal KiTTY++ runtime state next to the executable/config directory, so you can carry KiTTY++, its sessions, and its SSH trust cache on a USB stick. Saved sessions are one file each, at their folder path (`Sessions\Linux\web\srv01`), and SSH host keys, SSH host CAs, the random seed, recent-session state, and the update-check cache are file-backed as well.

**Protecting passwords in portable mode:** the first time a portable install saves an auto-login or proxy password, it offers to set a **master password**, which encrypts saved passwords so the store *does* move between machines. **The master password is never stored and cannot be recovered — if you forget it, the passwords it protected are lost** (you clear and re-enter them). To supply it non-interactively use `-masterpwfile <file>` (kitty.exe, kitty_portable.exe and the command-line tools; anywhere on the command line, `-load` included): the first line of a file **only you can read** — owner you, Administrators or SYSTEM, no other account or group with read access, the check Windows OpenSSH makes on a private key. A file others can read, or one on a FAT/exFAT drive such as a USB stick, is refused with the reason and the `icacls` fix, so the master password cannot travel on the stick beside the store it protects. Cancel the offer and the password is not saved (a password stored before stays as it was); **Use DPAPI (this PC only)** in the same box protects passwords for the current Windows account instead - they will *not* decrypt on another PC - and keeps that choice in this PC's kitty.ini. While the store is locked, a save never changes a stored password: it keeps the stored one and reports it. The same when Windows (DPAPI) cannot encrypt a password, in the registry or in a portable store: the stored one stays, never the plain password. `[KiTTY] PortablePasswordProtection` settles the choice up front — `dpapi` always uses DPAPI and puts up no question (it cannot be combined with `-masterpwfile`), and `legacy` keeps the classic plaintext form (really - don't do this if you value your passwords).

**Where the master password lives:** in a `Security` folder inside your portable store, next to the sessions — so the whole folder moves to another PC and still works. If you run several portable copies that share one master password, copy that `Security` folder into each of them.

**Turning the master password off — and why KiTTY++ may keep requiring it.** Switching protection off (`[KiTTY] PortablePasswordProtection=dpapi`) changes what is written **from now on**. It does not rewrite what is already saved: each stored password carries its own marker label on how it was protected, so passwords saved earlier are still master-password-protected and KiTTY++ still requires the master password when you open one of those sessions. Each session converts itself the next time it is **saved**, so the prompts fade as you use and re-save your sessions — but a session you rarely save keeps requiring it.

To convert everything in one go, use **Export all…** followed by **Import all…** into the same store: imported passwords are re-protected by the store they arrive in, which is DPAPI once you have switched. That covers named proxies as well as sessions. With `PortablePasswordProtection=dpapi`, KiTTY++ does not prompt for the master password at startup; a password still protected with it brings the prompt when its session is used. Delete the exported folder afterwards — while it exists it holds every one of those passwords, protected only by the password you gave the export.

**If you have forgotten the master password there is no way back.** It is not stored anywhere and the protected values carry everything needed to check a password but nothing that can reveal one, so no setting, button or reinstall can recover them. The only remedy is to clear those passwords and type them in again. KiTTY++ deliberately offers no "remove protection" button, because the only thing such a button could honestly do is destroy the passwords it was protecting.

**Command-line tools use the same store:** `klink`/`kscp`/`ksftp` find the `kitty.ini` the way kitty.exe and kageant do (`KITTY_INI_FILE`, else beside the exe, else `%APPDATA%`). When it sets `savemode=dir` — or a portable layout sits beside it — they load sessions and check host keys in that folder store, with its file endings, instead of the registry. To make one call use the registry anyway, point `KITTY_INI_FILE` at an ini without `savemode=dir`. A loaded session's **stored password** logs in, as in kitty.exe: once, after key and agent, unless `-pw`/`-pwfile` is given; refused, the console prompt follows (under `-batch` the tool stops); Default Settings' password is never used. Passwords a **master password** protects are unlocked there too: interactively the tool prompts on the console (no echo, three tries); for scripts `-masterpwfile <file>` (the permission check above) or `-masterpwfile -` (first line of standard input; klink passes the rest on to the server). Under `-batch`, or with no console for the prompt, a missing or wrong master password stops the tool. Tools KiTTY++ starts itself never need it.

**`KITTYPP_DIR`:** every program of the suite sets this environment variable to its own folder when it starts, fresh each time — so `%KITTYPP_DIR%\…` in a file or folder setting follows a USB stick to another drive letter. Programs it starts inherit it.

**How to enable:** Use the dedicated **kitty_portable.exe** (defaults to file mode), or place a `kitty.ini` next to `kitty.exe` containing `[KiTTY]` then `savemode=dir`. The release includes `kitty.ini.example` as a commented, inert starting point; copy/rename it only when you want an active config file.

(no screenshot)

### Importing old sessions

**First run: your PuTTY sessions are already there.** The first time KiTTY++ starts on a machine where it has no settings of its own but PuTTY does, it copies PuTTY's sessions into its own store, so you open onto your familiar list instead of an empty one. PuTTY is left untouched — it is a copy — and if KiTTY++ finds one of its own backups from a previous install it restores that instead. This happens once, silently, in registry mode; the panel below is the way to bring sessions over by hand at any later time.

**Application > Migration** lists the sessions in the old KiTTY (`9bis.com`) and PuTTY registry hives and copies the ones you select into KiTTY++'s own store. The panel appears only when such a hive actually holds sessions.

**Application > Migration > (old) KiTTY Folders** does the same for sessions kept in files, written by an old KiTTY or by this one: point it at a folder (a portable KiTTY, a copied `Sessions` directory), press Scan, and every session file in it and its subfolders is listed with its path and state - only real session files, so a README or a log beside them stays out. A **Suffix to remove from file names** field, filled in from the old store's putty.conf, shows the names as they will be imported. Pick the target folder (`KiTTYimport` is offered) if you want to change it do a new Scan and import the selected rows; nothing is overwritten - a taken name becomes "name (folder)" - and a password this KiTTY++ cannot decode is left out rather than blocking the session.

- **The old store is never changed.** An import takes a copy; the original stays where it is, and you can import it again.
- **An existing name is never overwritten.** The copy is called `work (PuTTY)` or `work (old KiTTY)`, numbered if that name is already taken as well.
- **Settings this version no longer has are not carried over**, and the import reports them when it finishes.
- **Saving under a name an old store has** does not touch the old store either. The new session is written to the KiTTY++ store and hides the old one from then on if the old stores are shown in the list, Save puts up a question first that states exactly that. A name that exists in the KiTTY++ store and was not loaded gets the usual "replace?" question instead.
- **Loading by name follows the same switch.** While the old sessions are hidden, a name that lives only in an old KiTTY or PuTTY hive is not found by `-load`, `@name`, the launcher, or the command-line tools `klink`/`kscp`/`ksftp` — the same as it is not shown. With the default `auto` the old stores retire themselves for loading too, the day this KiTTY++ has sessions of its own; import the ones you still use, or set `showforeignsessions=yes` to keep loading them. The importer above always sees both hives regardless of the switch.

Two settings are left behind deliberately:

- `OSC52WarnBeforeClipboardSync` meant "warn before a host writes to the clipboard", so its usual value of *off* meant hosts could write to it silently. This version puts up the question once per session instead, and carrying the old value across would switch remote clipboard writes on for every session you import.
- `CheckUpdateStartup` belongs to the installation now (`[KiTTY] checkupdate` in `kitty.ini`), not to a session.

`SaveWindowPos` **is** carried over. It is called `SetWindowPos` now, and a session that still has the old name is read through it — on import and on an ordinary load. A pinned position that is off-screen is moved onto the nearest monitor, so an old session cannot put a window out of reach.

(no screenshot)

### Set values in every session (registry store)

A file `KiTTY.ses.updt` beside kitty.exe holds value lines as in a `.reg` file (`"TermWidth"=dword:00000064`). At the next start KiTTY++ writes `KiTTY.ses.updt.reg`, one section per saved session (Default Settings included) with those lines, and deletes the `.ses.updt`. Importing the `.reg` (a double click, or `reg import`) sets the values in every one of them, also where a session has its own value. A line `"TermWidth"=-` deletes the value from every session instead. Sessions saved after that start are not in it. The sessions are read from the registry: with a portable store the `.reg` holds no sections.

### Shortcuts for pre-defined commands

KiTTY++ lets you define your own list of pre-defined commands that appear in a dedicated **User Command** submenu of the KiTTY++ menu — the one you get by right-clicking the title bar, or by holding Ctrl and right-clicking anywhere inside the window. The submenu is only shown once at least one command is defined, so an empty `Commands` key means no menu entry at all. Each command you define is automatically assigned a keyboard shortcut (Ctrl+Shift+A, Ctrl+Shift+B, and so on, in the order the store lists them — the menu label shows which letter a command got), so you can fire frequently used commands instantly. You can add as many commands as you like, and define them globally, per saved session, or per session folder. If the shortcuts ever clash with another program running inside the window (for example Midnight Commander), you can turn them off by adding `shortcuts=no` under a `[KiTTY]` section in your `kitty.ini` file.

**How to define them.** There is no editor for this yet — the commands live in the
settings store and are edited by hand.

In registry mode (the default), each command is one **value** under a `Commands`
key. The value *name* is the menu label; the value *data* is what gets sent:

| Scope | Key |
|---|---|
| Global | `HKCU\Software\kapper.net\KiTTY\Commands` |
| Per folder | `HKCU\Software\kapper.net\KiTTY\Folders\<folder>\Commands` |
| Per session | `HKCU\Software\kapper.net\KiTTY\Sessions\<session>\Commands` |

The data is tried as a **filename** first: if it points to a readable file, every line
of that file is sent in turn; otherwise the text itself is sent. Either way it
goes through the same send-text path as the other KiTTY++ shortcuts, so `\n` sends
Enter. Session keys use the escaped session name (spaces become `%20`).

In portable / `savemode=dir` mode the same lists are files under
`<configdir>\Commands` (and `Sessions_Commands\<session>`), one command per line
in the form `label\command\` — the trailing backslash is required. **Accelerators
are not assigned in this mode**: the directory reader builds the menu without
them, so the commands are click-only.

**About the Ctrl+Shift+letter accelerators.** The first 26 commands get one each,
in the order the store enumerates them — which is not necessarily the order you
created them in, and can shift when you add or rename a command. The menu label
shows which letter a command actually has; trust that rather than counting. A
letter with no command behind it is left alone, and an explicit binding in
`[Shortcuts]` always wins over the accelerator, so you can bind e.g.
`eventlog={CONTROL}{SHIFT}L` without it being swallowed. To turn the whole
mechanism off, set `shortcuts=no` in the `[KiTTY]` section of `kitty.ini`.

<img src="docs/features/img/menu_usercommands.png" width="672" height="601" alt="User commands with their Ctrl+Shift shortcuts in the terminal menu">

### Session launcher

The session launcher gives you a quick way to open your saved sessions without digging through menus. It lives in the system tray and lists your sessions organized into menus and sub-menus that mirror your session folders, using the backslash (\) as the separator. By default it builds its menu from your saved sessions and writes nothing, but you can also arrange the menu yourself and keep it fixed (`[Launcher] reload=no`). It also includes an **Open Sessions** menu that lets you hide and unhide running sessions, removing them from the desktop and taskbar when you have too many open at once. When the launcher detects that a newer KiTTY++ release is available, the tray tooltip mentions the available version and the launcher menu shows a disabled **Update available: KiTTY++ ...** line, so the notice is not lost if a Windows tray balloon is suppressed.

The launcher lists up to 4096 sessions; past that the menu ends with **(N more sessions not shown)**. A left click on its tray icon opens the menu at once, a double click opens a new configuration box, Manage Sessions or Quick Connect (**Tray icon double-click opens:** on Application > KiTTY++ Settings > Launcher; a running launcher follows a change at once), and a click on the icon while its menu is open closes the menu. **Global hotkey:** on the same panel (e.g. `Ctrl+Alt+K`, `[Launcher] globalhotkey`) does what the double click does, from any program; **Apply** beside it stores it only when the combination is free (or the running launcher already holds it as this hotkey) and otherwise reports why; typing alone stores nothing. Empty + Apply removes it. A session hotkey with the same combination loses it to the global one, and the launcher's conflict balloon lists that session. Both tray menus open beside the icon, away from the taskbar edge; without a visible icon they open at the pointer.

A right click on a session folder inside the open menu offers **Open all ... sessions in** that folder: the sessions directly in it, not those of its subfolders. More than eight sessions require a confirmation first, and they start one after the other. A right click on a saved session in the menu offers **Open in WinSCP** and **Open in FileZilla**, each when it is installed. The same from the command line: `kitty.exe -load <session> -winscp` or `-filezilla`.

The **Open Sessions** menu - a right click on the tray icon opens it directly - lists every open KiTTY++ window, and its label counts them: **Open Sessions (12, 7 hidden)**. Each entry shows the saved session (`user@host` for a window opened without one) with the live window title after it, `prod-db - root@db1: ~`; hidden windows come first, then the visible ones, alphabetical within each group. A visible window is ticked, a hidden one carries a round bullet - both drawn by Windows, so they follow the light or dark menu theme. Choosing one hides or shows it, **Hide all** and **Unhide all** do that for all of them; a window sent to its own tray icon is listed as hidden, and choosing it brings it back from the tray. A window whose session is over (connection closed or lost, window still open) shows **(disconnected)** after its entry and stays choosable, so it can be restarted. Above 25 windows, those of sessions filed in a folder move into one submenu per folder, and an entry whose first letter is unique in its menu has that letter as its keyboard key. **Terminal Name...** in a terminal's system menu (**Window**) gives one window a name of its own - shown in front of the window title, so on the taskbar too, and in front of its entry in Open Sessions: ten windows to one jump host read `db - jump - ...`, `web - jump - ...`. The name lives with the window and is not saved; `-winname <name>` gives one window its name from the command line, and the name reaches the far end as `%KITTY_WINDOW%`. An unnamed window sends the session name there instead - `db` for the first window, `db-2`, `db-3` for the next, the lowest number free among the session's open windows, kept across a Windows restart (`-winslot <n>`); the session's **Terminal Name base** (Connection > Login > Environment) replaces the session name in it, and is never displayed. `%KITTY_WINDOW%`, `%KITTY_SESSION%`, `%KITTY_USER%`, `%KITTY_HOST%`, `%KITTY_PORT%` and `%KITTY_HWND%` are replaced on every connect in the environment-variable values (the server needs `AcceptEnv KITTY_*`), the SSH remote command and the auto-command. How to make a window land back in its own tmux, screen, abduco or zellij session after a drop or a reboot - server side, KiTTY++ side, with or without changing `sshd_config` - is in **[docs/TERMINAL-REATTACH.md](docs/TERMINAL-REATTACH.md)**. A right click on a window's entry in Open Sessions offers the same **Terminal Name...**, which is how a hidden window gets one. **Show one window at a time** changes what choosing a window does: ticking it keeps the topmost visible window and hides the others at once, and while it is ticked, the chosen window is shown and every other KiTTY++ window is hidden, so the list works as a switcher between sessions that share one place on the screen. **Show next window on close**, under it, brings the window shown before up by itself when the current one is closed (or the first entry of Open Sessions). Both settings last until the launcher exits.

A hidden window has no taskbar button and no tray icon, so it does not depend on the launcher staying alive: when the launcher is killed or crashes, every window it hid shows itself again after 3 seconds. **Application > KiTTY++ Settings > Launcher** sets that delay (`[Launcher] unhideafter`); 0 keeps hidden windows hidden until a launcher is started again, which lists them.

**How to enable:** Run **`kitty.exe -launcher`** to open the tray launcher listing your saved sessions, or use **Start Launcher Now** at the bottom of **Application > KiTTY++ Settings > Launcher**; **Start Launcher at Login** there (the same setting as **Start at login** in the launcher's menu) starts it with Windows.

You can keep individual sessions out of the launcher menu while leaving them in the normal session list: tick **"Hide this session from the launcher"** on the session's **Session > Startup** panel (Launcher configuration).

For favourite sessions, you can assign a **global hotkey** in the session's **Session → Startup** panel. The hotkey is registered only while `kitty.exe -launcher` is running; when you save a session, a running launcher is notified and refreshes its registered hotkeys automatically. The same panel includes a check button that reports whether the combination is currently available or already reserved by Windows/another application — and it lists any saved session already holding the combination. When two sessions end up claiming one hotkey anyway (an import, save), the launcher balloons at startup showing who won; clicking the balloon opens the winner's settings.

<img src="docs/features/img/config_hotkey.jpg" width="585" height="497" alt="Global hotkey">

<img src="docs/features/img/ex_launcher.png" width="599" height="300" alt="Session launcher: the tray menu with a folder open">

### Automatic logon script

KiTTY++ can automatically respond to a server's login prompts using a simple challenge-and-response script. You write a plain text file that alternates lines: an expected piece of text the server prints (such as `login:` or `password:`), followed by the text KiTTY++ should send in reply. This is handy for automating connections to passive protocols like telnet, where you can have your username and password sent for you. Note that it cannot handle SSH authentication, since SSH builds authentication into the protocol itself rather than exchanging plain prompts.

The script is stored with the session and protected at rest, the same way a stored password is, but the configuration box shows and edits it in the clear: one entry per line, expected text and reply alternating.

**How to enable:** Configuration > **Connection > Login**, *Login script*: type the lines directly, or use **Load from file** to read an existing script in. You can also launch with **`kitty.exe -loginscript <file>`**. It runs on connect, on **Restart Session**, and on every automatic reconnect.

⚠️ This and the **rutty** scripting under *Session → Scripting* both watch what the server sends. If you configure both, KiTTY++ warns you and runs the login script first; prefer one or the other per session.

(no screenshot)

### Automatic logon script (RuTTY patch)

Based on the RuTTY patch, this lets you automate actions on a session by running a small script as soon as you connect. The script uses simple waitfor/halton commands to watch for text from the server and send responses, so common logon sequences and repetitive steps happen for you automatically. It is a handy way to script logins and routine interactions without typing them each time.

**How to enable:** Configuration > **Session > Scripting**: set a RuTTY script (waitfor/halton style). It plays automatically once connected. You can also run a script on demand in a live session: system menu > **Tools > Run script file**. Application > KiTTY++ Settings > **Automation** turns the whole engine off for the installation (`scriptmode=no`, in `kitty.ini` with a folder store, else in the registry under `HKCU\Software\kapper.net\KiTTY`). How to write script files, the login script and the escapes: [docs/SCRIPTING.md](docs/SCRIPTING.md).

**Script file format** (see [docs/examples/logon-script.ksh](docs/examples/logon-script.ksh)):
a script is a plain text file sent line by line. With **Wait for a prompt before
each line** enabled, KiTTY++ waits until the server's output ends with the
**Wait-for text** (e.g. `$`) before sending the next line, aborts when the
**Halt-on text** appears, and gives up after the configured **Timeout**. Lines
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
prompt. The prompt the last line brings back is owed to the next script: that
script waits for it before its first line, also with **Except for first
command**.

<img src="docs/features/img/config_rutty.jpg" width="585" height="497" alt="Automatic logon script (RuTTY patch)">

### Script bridge

Another program on the same desktop - an AutoHotkey script, a test tool, anything that can send `WM_COPYDATA` - hands a terminal a script to play, as **Tools > Run script file** plays one. The same engine runs it with the session's own settings: delays, wait-for, halt-on, CR/LF. At the level `prompt` the program can also bind itself to the terminal: it then gets one message each time the set pattern ends the host's output. The message holds the matched pattern only, never a byte of the session. This replaces RuTTY's AutoHotkey interface, which classic KiTTY carried and the 0.84 port dropped.

**How to enable:** two switches, both off by default.

- The installation's level: Application > KiTTY++ Settings > **Automation > Script bridge**, `scriptbridge=no|inbound|prompt` (`yes` means `inbound`), in `kitty.ini` with a folder store, else in the registry under `HKCU\Software\kapper.net\KiTTY`. `scriptmode=no` turns the bridge off too.
- The session's arm: **Session > Scripting > Accept script bridge messages for this session**, or **Tools > Accept script bridge** on a running window.

**The key:** every message starts with the script bridge key, its own key and not the broadcast key. The installation's is on Automation > Script bridge > **Script bridge key of this installation:** (`scriptbridgekey`, derived from the installation's location until one is set; **New key** sets a random one). A session can have its own: **Session > Scripting > Script bridge key:** (`ScriptBridgeKey`).

**The messages** (`dwData` of `WM_COPYDATA`; `<key>` is the script bridge key):

| id | name | direction | data |
|---|---|---|---|
| 5 | `_send` | in | `<key>\0<script>`, at most 64 KiB |
| 6 | `_enable` | in | `<key>\0` then `1` = the window in `wParam` gets `_prompt`, `0` = no more |
| 7 | `_set` | in | `<key>\0<pattern>`: the prompt pattern, in the Wait-for form (`"a" "b"` for several), empty clears it |
| 8 | `_prompt` | out | the pattern that matched; `wParam` is the terminal's window |

`_enable` and `_set` need the level `prompt`. The window bound by `_enable` must run as the same user, at an integrity level no lower than the terminal's. It is checked again before every `_prompt` (same window, same process). A window that does not answer within 1000 ms is unbound, the session goes on. Nothing is ever found by window title. Every acceptance and every refusal is a line in the Terminal Window's Event Log, without the script or the pattern.

Not a security boundary: a program running as the same user can type into the session by other means. Like the broadcast, the switches stop accidents and keep the feature off until it is wanted.

How to write such a program, with tested examples in PowerShell and AutoHotkey v2: [docs/SCRIPTING.md](docs/SCRIPTING.md).

### URL hyperlinks

KiTTY++ can detect URLs in the terminal output and turn them into clickable hyperlinks, so you can jump straight to a web address without copying and pasting it. You decide how links behave, including whether they are underlined, which modifier key activates them, and which browser opens them. This makes it quick to follow links that appear in logs, command output, or chat sessions.

Programs that send OSC 8 hyperlinks (e.g. `ls --hyperlink` or Textual and Rich applications) get them clickable too, with the target the program sent. Such a link opens at once only when its text is its target and it is an http, https, ftp or mailto address. Any other shows its target and needs a confirmation.

**Hovering an OSC 8 hyperlink shows its target, and look-alike links are caught.** The target of an OSC 8 link appears in a tip under the pointer (`HyperlinkPreview`, on). A short web target the tip has shown opens without confirmation. The confirmation shows the host on a line of its own and marks in red a text reporting another host and a punycode host. A web address with a host written as a number or encoded is not opened. One that logs in with a user name before the host gets a red line showing host and the user, with the password shown as `****`. A target whose query carries an address of another owner (a redirect) gets a red line displaying that host. Links the regex finds follow the same number and user rules. Refused targets stay refused in every confirmation mode.

**OSC 8 `file://` links from the server.** GNU `ls --hyperlink` writes `file://<host>/<path>` for every name. A click on such a link whose host is the session's server downloads the file through Get File: the Save-As opens with the name filled in. The transfer window then stays open with **Open** and **Open File Location (Folder)**. A click on either closes it. The file goes through Windows' Attachment Services, as a browser download does: the zone mark (Mark of the Web) by Windows' policy and the antivirus scan. **Open** runs through them too, with Windows' own prompts. A block by policy, a failed scan or a removed file is reported in the transfer window, and then **Open** is not offered. Programs and scripts (by the last extension, as Windows judges it) get **Open File Location (Folder)** only. Without Attachment Services (Windows XP before SP2) KiTTY++ writes the Internet-zone mark itself. A folder opens in WinSCP, else in FileZilla. With neither installed, the path goes to the clipboard and the folder's listing to the transfer window. The host counts as the server when one of these reports it: OSC 3008 `hostname=`, the first OSC 7 host, OSC 1337 `RemoteHost=`, the first window title `user@host`, the session's Host Name (a short name matches the first label of a full one), a shared DNS address, or `hostname` run once on the server by klink (only over a shared connection or a login without a prompt). Once the shell has moved on to another host, no link is matched. A host that is not matched, or a file missing on the server, shows the link with **Open**, **Copy path** and **Close**. **Open** hands the link to Windows, which sends the Windows login to that host over SMB. **Copy path** copies the decoded path. A path outside ASCII can only be copied for now. Links to this PC open as before.

**Underline hyperlinks** is Always, On hover or Never (`HyperlinkUnderline` 1, 2, 0). On hover underlines the whole link under the pointer, including every piece of an OSC 8 link that shares its `id=`.

**Custom regex** (with **Use the default regular expression** cleared) is checked as you type: while it does not compile, a red line under the field shows the error. A session started with a pattern that does not compile finds links with the default pattern; a notice and a line in the Terminal Window's Event Log report the error.

**How to enable:** Configuration > **Window > Hyperlinks**: **Detect URLs in the output (regex)** (`HyperlinkScan`) and **Allow OSC 8 hyperlinks** (`HyperlinkOSC8`), per session, both on; **Show the target of OSC 8 hyperlinks on hover** (`HyperlinkPreview`). Also **Underline hyperlinks**, whether Ctrl is required to activate links, browser and optional hand cursor on hover. **Confirmation before opening a link** (`HyperlinkConfirm`) chooses Always, When the link looks risky (the default) or Only for non-web links. Ctrl+click a URL in the terminal to open it by default.

<img src="docs/features/img/config_hyperlinks.jpg" width="585" height="497" alt="URL hyperlinks">

---

## SSH and network

### In-terminal (inline) security confirmations

KiTTY++'s SSH security confirmations — an unknown (first-seen) host key, a changed host key, or a weak/legacy algorithm (including key exchange) — are shown as dialog boxes by default; the session goes on behind them - output, keepalives and a server's close. Each can optionally be shown **inline in the terminal instead**, OpenSSH-style: the details are printed in the session window and you answer by typing, so the prompt never steals window focus. Every choice the dialog offers is available inline too, so nothing is lost by going inline.

- **Unknown host key** — type `yes` to accept and cache the key, or `once` to connect this time without caching it (anything else cancels).
- **Changed host key** — a deliberate two-step confirmation. Type `yes` to accept the new key for *this* connection; then, because KiTTY++ cannot verify the authenticity of a plain SSH host key (it is trusted on first use), type the exact word `confirmed` to *replace* the stored key for future connections. A reflexive `yes` gets the question again rather than being accepted; `no` or Enter keeps the old key and connects once; `Ctrl-C`/`Ctrl-D` abandons. The heading and security warning are highlighted.
- **Weak algorithm / key exchange** — type `yes` to accept the risk and continue.

During an already-authenticated session (a rekey) the running program owns the terminal, so these cannot be prompted inline — KiTTY++ prints the details and abandons the connection instead (reconnect to review). Connection error messages can likewise be shown in the terminal rather than a box (see `modalerrors`).

**How to enable:** in `kitty.ini [KiTTY]`, set `modalnewhostkeyconfirmation`, `modalchangedhostkeyconfirmation` and/or `modalweakkeyconfirmation` to `no` (default `yes` = classic modal dialog). Each is independent, so you can keep some prompts modal and make others inline.

### Accept new host keys

Unknown Host-Keys can be stored on first contact without confirmation, as OpenSSH's `StrictHostKeyChecking=accept-new`: trust on first use, recorded in the Terminal Window's Event Log (klink, kscp and ksftp: on standard error, `Host key stored (accept-new): ...`). A changed key is never accepted this way: the usual changed-key question follows, and under `-batch` the connection ends with exit code 1.

**Only for a server with no stored key.** Host keys are stored per type (ssh-rsa, ssh-ed25519 and others). When the host and port already have a key of another type, the new key requires the usual confirmation with one more line listing the stored types. Under `-batch` the connection ends with exit code 1. The reason: KiTTY++ requests the key types it knows first, so a changed key of a known type is caught. Someone posing as the server can offer only a type with no stored key and so skip that comparison. A server that really switched its key type gets the question once.

**How to enable:** per session, Configuration > **Connection > SSH > Host keys** > **Accept new host keys** (`AcceptNewHostKeys`, off by default); for one run, `-accept-new` (kitty.exe, klink, kscp, ksftp); for every session, Configuration > **Application > Security > Host Keys > Settings** > **Store an unknown host key without confirmation (every session)** (`[KiTTY] autostoresshkey=yes`). The global setting only switches it on: `autostoresshkey=yes` applies to every session, whatever the session's own setting. With `autostoresshkey=no` (the default) each session's setting decides.

**Jump hosts.** `-hostkey` and `-accept-new` apply to the host itself. The key of an SSH jump host has two switches of its own (kitty.exe, klink, kscp, ksftp): `-proxyhostkey <fp>` (may be repeated) pins it. `-proxy-accept-new` stores an unknown one. Both reach the first jump host only. A changed key is always refused. `-J [user@]host[:port]` is the short form of `-proxytype ssh -proxyhost -proxyport -proxyuser` for one jump host. A chain with a comma is refused. `klink -scan -J ...` scans the host behind the jump host and reports its keys only. A refusal on the jump host reads `jump host <host> port <port>: ...`.

### Host key update

After the login an OpenSSH server lists all its host keys (OpenSSH's `UpdateHostKeys`, the `hostkeys-00@openssh.com` extension). KiTTY++ requests a proof of each key the store does not hold: the server signs it for this connection. A proven key of a type with nothing stored is stored. A proven key of a type stored with another value is stored beside it, up to **Keys per type and host**. With `hostkeyspertype=1` it replaces the stored key. A stored key the server no longer offers is removed, its time stamps with it. A failed or missing proof leaves the store unchanged for that connection: only that key's line is written. The key this connection was verified with is never removed. A server list with more keys of one type than `hostkeyspertype` is not used. Its new keys of that type are proven first, then the line gives the reason, so it lists only keys the server proved. Each change is a line in the Terminal Window's Event Log (klink, kscp and ksftp: on standard error too), for example `Host key stored (proven by the server): ...`. kitty.exe also shows a notice for each stored key. A click on it opens the Host Keys leaf filtered to the host. With `updatehostkeys=ask` all changes of a connection are put to you first, in the form set for **Unknown host key**: lines in the terminal with the answer on a notice, or a box (klink, kscp, ksftp: a question on the console). With no answer nothing changes. With the Windows Event Log records on (KiTTY++_Session or Application log, see Windows Event Log), each change is also event 213 (kitty.exe, source KiTTY++_kitty) or 313 (klink, kscp, ksftp, source KiTTY++_cli), result stored, added, replaced, made-primary, removed, proof-failed, refused, over-limit, declined or unanswered.

**Only on a verified connection.** The update runs when the server's key matched the stored one, or was stored by this connection (Accept, accept-new). It does not run for Connect Once, for a key from the session's manual host keys, for a certificate, or with `readonly=yes`. A DSA key (its proof is an SHA-1 signature) and a key of a type below the warn line of the session's host-key list are never stored this way: one line in the Terminal Window's Event Log reports each with the reason.

**Why:** a server that later switches its key type is then compared like any known key. Without the update the new type gets the unknown-key question, accept-new included: a key of another type is stored.

**How to set it:** Configuration > **Application > Security > Host Keys > Settings** > **Keys the server proves (hostkeys-00)**: **Store and notify**, **Confirm each change** or **Ignore** (`[KiTTY] updatehostkeys`: `yes`, the default, `ask` or `no`). On the same leaf **Keys per type and host** (`[KiTTY] hostkeyspertype`, 1 to 32, default 2). Both hold for kitty.exe, klink, kscp and ksftp.

**Rotating a host key on the server.** Generate the new key. Add it as an additional `HostKey` line in `sshd_config` beside the old one. Reload sshd. Clients learn the new key at their next login, proven by the server. Give the clients time to connect, some weeks. Then remove the old `HostKey` line. Clients remove the old key at their next login. The new key may be of the same type as the old one. KiTTY++ stores it beside the old key (**Keys per type and host**, default 2). With `hostkeyspertype=1` the new key must be of a type the server does not offer yet (for example ed25519 beside rsa).

**Retiring a key type.** Remove its `HostKey` line and reload sshd. Clients drop that type at their next login.

A client that does not connect in between gets the changed-key warning once the old key is gone. So does a client with `updatehostkeys=no` or `readonly=yes`.

### Automatic password

KiTTY++ can log you in automatically to telnet, SSH-1 and SSH-2 servers by storing a password alongside the session. For SSH connections the password is supplied during authentication; for telnet it is sent once the connection comes up, just as if you typed it, and you can even send several lines (for example a login name, a password, and a command) by separating them with `\n`. Because the stored value is tied to the host, a password cannot be saved in a session that has an empty hostname.

**How to enable:** Configuration > **Connection > Login > Auto-login password**. It is stored with the session and sent automatically at SSH login. Tick **Show password** beside the field to reveal the stored value. As of 0.84.1.38 the password is **encrypted at rest with Windows DPAPI** (tied to your Windows account), rather than stored reversibly; existing/legacy passwords still load and are re-encrypted on the next save. NOTE: a one-time security warning still appears when you set one. DPAPI is machine-bound (it defeats offline/cross-user theft, not same-user malware, and does not move to another PC) — for the strongest security, prefer SSH public-key auth (kageant). In **portable mode** you can additionally protect it with a **master password** for cross-machine portability, which — unlike DPAPI — cannot be recovered if you forget it (see *Portable mode*). The master password is required **once per running KiTTY++**: unlocking it once shares it with the session windows KiTTY++ opens next — from the config box, *New Session*, *Duplicate Session*, or the tray launcher — so you are not prompted again for each window. The unlock is handed only to KiTTY++'s own child processes (through an inherited handle, wrapped in memory with Windows CryptProtectMemory); the saved files stay master-password-encrypted at rest.

<img src="docs/features/img/config_password.jpg" width="585" height="497" alt="Automatic password">

### Passwords in memory

Every password of the running session — the auto-login password, the proxy password, a named proxy's password — is kept **encrypted in memory** with Windows `CryptProtectMemory`, scoped to this process, and decrypted only into a short-lived buffer at the moment it is used: at SSH login, when a proxy authenticates, when a password field is shown in the configuration box. The buffer is wiped as soon as the value has been handed over. That covers the resting state — crash dumps, the pagefile, a memory image taken while the window sits open — which a wipe on close cannot, because a crash never runs one. The login script stays encrypted in memory while it waits to run, and the key unlocked by the master password and a -masterpwfile passphrase are held protected with Windows' memory protection where Windows offers it.

Two places the password used to leave the process are covered too. **Duplicate Session** and the tray launcher hand the new window its settings through a shared memory section; the passwords in it are now encrypted for your logon, and the new window re-encrypts them for itself. And **Send/Get file** never puts a password on the `kscp`/`ksftp`/`klink` command line, where every process lister and audit log on the machine can read it. A `kscp`, `ksftp` or `klink` of this release gets it **in memory**: a block only that one started process inherits, the password in it encrypted for your logon, `-pwhandle` with a handle number on its command line (`-proxypwhandle` for the proxy's or jump host's password) - no file on disk at all. The tool takes it once and wipes it. A helper that cannot take a password that way - an installed `kscp` from an earlier release, or PuTTY's own `pscp`/`psftp`, which KiTTY++ falls back to when no `kscp` is present - gets no password at all. The transfer window states it. A login by key or through the agent still works. KiTTY++ queries the helper itself rather than guessing from its file name.

The transfer window reports which of those happened, in one line above the tool's output, whenever a password was in play: *Password handover: encrypted, in memory handed to this helper alone*, or *Password not handed over: this helper cannot take it in memory. A current kscp, ksftp or klink of KiTTY++ is needed for that.* A login by key or through the agent hands over no password and prints no such line.

On a Windows too old to encrypt memory (before Vista), passwords are kept as they always were and the session prints one line reporting it, together with anything else that Windows cannot do. A password is never refused or dropped because the protection is unavailable. What this does not defend against: a debugger, or code running inside KiTTY++ itself, which can read a password during the moments it is in use.

**How to enable:** always on, nothing to configure.

### Key-file fingerprint pin

A session that authenticates with a private key file can record that file's SHA256 fingerprint. From then on, every connection checks the file against the record **before** offering the key or requesting its passphrase: a file whose fingerprint no longer matches — pointed at the wrong key, replaced, or tampered with — is refused with both fingerprints shown in the terminal and in the Terminal Window's Event Log, instead of being interacted with. The check also protects agent use of the configured key, since the agent key to prefer is chosen by matching against the same file. The pin is always over the key itself, never over a detached certificate, so certificate renewals from an SSH CA do not disturb it. The command-line tools (klink, kscp, ksftp) honour the pin of a loaded session too.

**How to enable:** Configuration > **Connection > SSH > Auth > Credentials** > **Record fingerprint of the key file** (reads only the public half — no passphrase involved), then save the session. Clear the **Pinned key fingerprint** field to switch the check off. Empty = no check (the default).

### Old and weakly protected key files

A PPK key file a login uses - the session's own or a jump host's - in the old version 1 format (no integrity check) or an **encrypted** version 2 file (its passphrase protected by a weak SHA-1 derivation, while version 3, KiTTYgen's default, uses Argon2) is reported in a notice and in the Terminal Window's Event Log before the connection, once per file per run - the login goes on. PuTTY shows a modal box in the middle of the login for version 1, and nothing for version 2. kageant shows the same notice for an encrypted version 2 key loaded at start or added by hand. It writes both warnings into the agent log (`ev="keyfile-warning"`, the path, `warning="old-format"` or `"weak-protection"`). Load the file into KiTTYgen and save it again to convert it.

**How to enable:** always on, nothing to configure.

### Private-key usage confirmation

When you store private keys in KiTTY++'s key agent (kageant), you can require an explicit confirmation each time a key is used. With this enabled, every session that needs the key triggers a pop-up requiring you to approve its use before authentication proceeds, giving you a clear chance to spot and refuse unexpected sign-in attempts. This adds a helpful safeguard against a loaded key being used without your knowledge. Thanks to [Patrick Cernko](https://people.mpi-klsb.mpg.de/~pcernko/pageant.html) for the original patch.

**How to enable:** For all keys at once, tick **"Require confirmation for every key use"** in the kageant tray menu (persisted, default off): every signing request then pops an allow/deny prompt showing the key. Or per key: generate a key whose **comment contains the word `confirmation`** (in kittygen the **Add confirmation** button beside the comment field appends it for you), then load it into **kageant.exe** — only that key requires confirmation. Or from **kitty.ini**: `[Agent] askconfirmation=` with the classic three states — `yes` (every use), `auto` (per-key comments only; the default), `no` (never — also silences the per-key prompts, for automation). A key set to **ask with Windows Hello** in its key details (**Confirm each use:**) gets the Hello check in every mode, `no` included: the global mode is a plain setting any program of the same user can write. kageant finds the ini on its own (`KITTY_INI_FILE`, else next to the exe, else `%APPDATA%`); when that file sets `[KiTTY] savemode=file` or `dir` — or, with no savemode line, when a portable layout (a `Sessions` folder or `KiTTYState` file) sits beside it — the ini is the authoritative store and the tray toggle writes back to it, so a **portable** kageant never touches the registry; the key-list window and the tray tooltip show *kitty.ini mode* when this is in effect. The related **“Notify on key use”** notification (default on) is controllable the same way with `[Agent] messageonkeyusage=yes/no`.

<img src="docs/features/img/config_kittygen.png" width="653" height="590" alt="kittygen with an Ed25519 key loaded">
<img src="docs/features/img/ex_kageant.png" width="732" height="488" alt="kageant key list with a key loaded">


### kageant — Windows OpenSSH agent integration

kageant (KiTTY++'s SSH agent) can act as the agent for the **Windows OpenSSH client** (`ssh.exe`), so the keys you load in kageant are usable by `ssh`, `scp`, `sftp` and any tool that runs Windows OpenSSH's `ssh.exe`. Git for Windows runs its own copy of `ssh` and needs one setting to use kageant: `git config --global core.sshCommand C:/Windows/System32/OpenSSH/ssh.exe`, or "Use external OpenSSH" in its installer (the kageant manual, Windows OpenSSH section). When enabled, kageant writes `%USERPROFILE%\.ssh\kageant.conf` (an `IdentityAgent` line pointing at its named pipe) and adds a marker-delimited managed block to `%USERPROFILE%\.ssh\config` that includes it. It is **off by default** so kageant never alters your SSH configuration unless you ask, and only its own marker block is touched (the rest of `~/.ssh/config` is preserved byte-for-byte, written atomically and keeping the file's permissions, with a one-time `config.kageant.bak` backup). By tools like `ssh-add` this handler is not used, a future agent release will cover this additional pipe-configuration.

**How to enable:** right-click the kageant tray icon → **Register as Windows OpenSSH agent**. Untick to remove the managed block again.

(no screenshot)

### Windows Hello protected keys

A private key can be protected by **Windows Hello** instead of a passphrase you
type. Protection does not re-encrypt your key in place: KiTTY++ writes a
*protected copy* whose real passphrase is a long random secret nobody ever
types, and puts that secret in a small `.hello` file beside the key, wrapped so
that only your Windows account on that machine can unwrap it. Unlocking is then
a face, a fingerprint or the PIN.

Every protected key also has a **recovery door**, and KiTTY++ refuses to create
one without it — Hello is bound to this machine and this account, so a
reinstall, a deleted passkey or another PC would otherwise mean the key is
gone. The door is your choice at protect time: a **printed secret**, which *is*
the key's passphrase and therefore opens the file in any PuTTY-compatible tool,
or a **recovery code** that only works together with the `.hello` file, so a
printout on its own is not a credential. Keep whichever you chose somewhere
other than the machine holding the key, and copy the `.hello` file whenever you
copy the key.

Where it works: **kageant** unlocks protected keys when it loads them (one
gesture covers a whole batch, and a short cache covers quick successive
unlocks); **kittygen** generates keys born protected, arms or disarms an
existing key, and lists and edits a key's doors; **kittygen-cli** covers scripts
with `--hello-recovery`; **KiTTY++ itself** opens a protected key configured in a
session, showing a prompt card in front of the terminal that requires it, so with
several windows open it is clear which one wants the authorization. Cancelling
the gesture falls back to a typed prompt that also accepts the recovery
passphrase, the recovery code or the printed secret.

File transfers work through the **agent** rather than the file: pscp, psftp,
WinSCP and FileZilla know nothing about the sidecar, so KiTTY++ does not hand
them a path they cannot open — load the key in kageant once and they get it.
If the agent does not hold it yet, the transfer window reports this before the
transfer runs, and the FileZilla/WinSCP hand-off puts up a question first.

**How to enable:** in **kageant**, right-click a loaded key → *Protect with
Windows Hello…*; in **kittygen**, tick *Protect with Windows Hello* when
generating, or use *Windows Hello doors…* on a key you already have. From
**kitty.ini**: `[Agent] hellocacheseconds=` sets how long one gesture keeps
covering further unlocks (default 60, `0` requires a gesture every time).
**Confirm key use with Windows Hello** on kageant's Settings > Security
(`[Agent] helloconfirm=yes`) demands a Hello gesture for every key-use
confirmation rather than a click. Windows Hello must be set up in Windows; on
a machine without it, protected keys open through their recovery door.

**Re-encrypt idle keys** (kageant): a decrypted key goes back to its
encrypted state a set time after it was decrypted or last signed, whichever
is later; the next use requires the passphrase and the clock restarts. The encrypted copy stays in memory, so
no file is re-read and the key stays listed. Settings, Security page: the
mode - *Off*, *Keys without their own timeout*, or *All keys* (per-key
values ignored, for a site whose rules demand it) - and the
time; a key's own time lives in its key details. From **kitty.ini**:
`[Agent] autoencryptmode=off|default|enforce` and `autoencryptseconds=` (seconds,
`10m`, `2h`, `1d`, or `use` / `immediately` for right after each signature; 30 s to 7 d). In kageant both time fields are combo boxes listing these values; any other time can be typed.

### kageant — forwarding to other SSH agents

kageant forwards key requests to other SSH agents on the same PC: KeePass with KeeAgent, gpg-agent, the Windows OpenSSH agent or another program's Pageant window. Programs see one agent: kageant's keys first, then the keys of each target. A signature or a removal for a key kageant does not hold goes to the first target that lists the key, after kageant's confirmation and destination rules. A target is served only while a KiTTY++ program or a program on the trusted list with the role `agent` holds its pipe or window. The Key List shows the forwarded keys with the program holding them (column **Held by**). The agent log records each use and confirmation of a forwarded key (event IDs 165, 166) and a refused or silent target (164). The setup for each agent and the programs that cannot be targets: [docs/AGENT-FORWARDING.md](docs/AGENT-FORWARDING.md). KeePassXC is no agent: it adds its keys to kageant, see [docs/AGENT-INTEROP.md](docs/AGENT-INTEROP.md).

**How to enable:** kageant **Settings > Forwarding**, **Add pipe...** or **Add window**. From **kitty.ini**: `[Agent] forwardtarget1=\\.\pipe\openssh-ssh-agent`. Windows Vista and later.

(no screenshot)

### kageant — load keys on startup

kageant can remember the keys you load and re-add them automatically at the next login, added **encrypted/deferred** (the passphrase is only requested the first time a key is actually used). After a passphrase-protected SSH-2 key is first used, kageant returns the long-lived in-memory key state to a Windows `CryptProtectMemory`-protected private blob and only unprotects/deserializes it temporarily for signing. Normally added SSH-2 keys use the same protected steady state. It auto-tracks the file paths of the keys you load; enabling the option also installs an autostart entry so kageant starts at login — replacing the need for a hand-made Startup shortcut. Only key-file *paths* are stored, never passphrases or key material.

In a **portable** install (kitty.ini authoritative — see the confirmation section) the list lives in kitty.ini instead of the registry, so it travels with the stick: keys inside the install folder are stored as paths relative to it (surviving a drive-letter change), and a key added from elsewhere prompts you to either copy it into the portable  folder or reference it where it is (machine-local). The autostart itself is machine-local either way: a portable kageant places a **login shortcut in your Startup folder** (registry-free), while an installed/registry-mode kageant uses the classic `HKCU\…\Run` entry. Both are pinned to the current machine and path rather than following the stick — handy for a fixed or unattended install — and disabling the option removes them. Because the agent is single-instance, if another kageant/pageant is already set to autostart from a different location, enabling this warns you (only one agent runs at a time; it does not touch the other entry). If a remembered key cannot be found at startup (e.g. the stick is on another machine), kageant shows a single tray notice and skips it rather than dropping it from the list. The tray launcher has the same one-click **Start at login** toggle (a Startup-folder shortcut) in its menu.

A key that was not there at startup stays on the list and is loaded when its file turns up — when a drive is plugged in, when a key that was unloaded with its media comes back, or when you press **Retry unavailable keys** in the key-list window, beside *Show unavailable keys* (useful for a file that came back over the network, or a stick that was already in when kageant started; the button is greyed out when no key is waiting). Either way the key is checked against the fingerprint kageant recorded for that path — the check is made on the key the agent actually ends up holding, not on a separate look at the file beforehand — and a key that is **not** the one it remembers is refused rather than kept: the key list shows its State as *mismatch* (the details of that key spell out what happened), and a tray notice reports it. No question is put up while you are logging in or plugging something in. If **you** replaced the key, open that row in the key list and use **Accept this key**: it shows the fingerprint recorded against the one the file holds now, and only then remembers the new one. A key with no fingerprint on record — one remembered by a version before 0.84.1.74 — is not loaded, at its own path or on another drive letter: it shows as *unverified* with a notice, and **Accept this key** loads it and records its fingerprint.

Keys that come back on a drive can sign again at once, so one notification reports them: "kageant: keys available again", with the count and the drive. A click opens the key list. The agent log records each key with its fingerprint, comment, file and trigger (event ID 117). **Settings > Agent > Notify when startup keys become available** (on by default, `[Agent] messageonkeyarrival`) silences the notification only.

**How to enable:** right-click the kageant tray icon → **Load remembered keys at startup**.

(no screenshot)

### kageant — reorder loaded keys

kageant offers its loaded keys to a server in list order, and the server tries them in turn — so the order matters when you hold several keys (offering the wrong ones first can even hit a server's "too many authentication failures" limit before the right key is reached). The key-list window has **Move Up** / **Move Down** buttons to set that offer order, e.g. to put your most-used key first. The chosen order is saved by key fingerprint and restored on the next start, including when *Load remembered keys at startup* is enabled. Reordering works independently of whether a key is still encrypted/deferred, already protected in memory, or temporarily unprotected for a signing operation.

To have a session use one key only, set that key's file in the session's **Connection > SSH > Auth > Credentials** box **Private key file for authentication**: its `.ppk`, or a `.pub` file with only the public key. With the agent running, KiTTY++ then asks the agent for that key alone and ignores the others.

**How to enable:** in the kageant key-list window, select a key and use the **Move Up** / **Move Down** buttons.

(no screenshot)

### kageant — lock the agent

The tray menu's **Lock agent** keeps the keys loaded but neither offers nor uses them until **Unlock agent**. Settings > Security, **Action when Windows is locked**: **No action** (the default), **Lock the agent**, or **Re-encrypt the keys**. A disconnected remote desktop counts as locked. Re-encrypted keys that have a key file require their passphrase when Windows unlocks, the others on first use.

`ssh-add -x` / `-X` lock and unlock kageant, when Settings > Security **Allow client programs to lock the agent (ssh-add -x / -X)** is ticked (off by default). A notification shows the program that locked, and the tray's Unlock agent clears its lock. After each wrong passphrase the next unlock is refused for 0.1 s per wrong passphrase so far, at most 10 s. After the tenth wrong passphrase programs can no longer unlock the agent, the right passphrase included, until Unlock agent in the tray menu; the keys stay loaded. The lock does not survive a restart of kageant.

**How to enable:** right-click the kageant tray icon → **Lock agent**; Settings > Security for the rest. From **kitty.ini**: `[Agent] lockwithwindows=keep|lock|reencrypt` and `allowipclock=yes`.

**Changes through agent forwarding.** A program on a server the agent is forwarded to may list the keys and log in with them, but by default it cannot add a key, remove one, or lock or unlock the agent: **Settings > Security > Block changes through agent forwarding (add, remove, lock)**, `[Agent] blockforwardedchanges=yes` (the default). A refused request is recorded with reason `forwarded`. kageant knows a forwarded agent by the binding its forwarding client sends (session-bind marked for forwarding: KiTTY++'s kitty.exe and klink, OpenSSH's ssh from 8.9). A client without it is not recognised.

**Programs built on PuTTY before 0.75.** They reach the agent through window messages (WM_COPYDATA) instead of the named pipe. kageant does not identify the program that sends such a request: any program can hand the request's file mapping to another program and pose as it. **Allow requests by window messages (PuTTY before 0.75)** on **Settings > Security** (`[Agent] allowwmcopydata`) is a legacy option and off by default. Such a request counts as coming from an unknown program: it never gets a key unlocked for another program. A notification appears once per run. A click on it opens that page. KiTTY++'s own programs use window messages only when the named pipe cannot be opened.

**The Windows OpenSSH agent pipe.** *Serve the Windows OpenSSH agent pipe* on kageant's **Settings > Agent** (`[Agent] opensshpipe`, off by default) makes kageant serve `\\.\pipe\openssh-ssh-agent` beside its own pipe: Windows' ssh.exe and ssh-add reach kageant with nothing else set. KeePassXC with "Use OpenSSH" hands its keys to kageant over that pipe, as a known program under kageant's normal rules. When another program holds the pipe (the Windows service OpenSSH Authentication Agent, Bitwarden, gpg-agent), a notice shows it and kageant serves its own pipe only. A click on that notice, or **Windows OpenSSH service...** under the checkbox, opens the service box: the service's state, then **Run as administrator** to stop it (and to disable it when kageant starts at login) or to turn it back on with its former start type. **Copy commands** puts the commands on the clipboard for a PowerShell started as administrator. The agent log records it (`agent-pipe`, event ID 162).

**Another program holds the Pageant window.** A window-only agent (Pageant before 0.75, KeePass with KeeAgent) holds the window of the window messages without a pipe. kageant starts beside it on its own pipe and creates no window of its own. A notice shows the program and its path. Programs that use window messages reach that program, not kageant. On Windows XP kageant does not start beside it (exit code 3): XP cannot read which program serves a pipe, so the agent check judges the window's owner there. The agent log records both cases (event ID 161).

**Leaving the Pageant window to another program.** KeePass with KeeAgent looks for the Pageant window once, when KeePass loads the plugin: if kageant holds it, KeeAgent serves no keys. **Settings > Security > Leave the Pageant window to another program (KeeAgent, gpg-agent)** (`[Agent] leavepageantwindow`, off by default, also a Group Policy) makes kageant create no window, so KeePass can start before or after kageant. Programs that use window messages (PuTTY before 0.75) then reach that program, not kageant. kageant's agent log does not record them. **Allow requests by window messages** is greyed while it is on. It applies at once: turned on, kageant closes its window (restart KeePass afterwards). Turned off, kageant creates the window again, unless another program holds it by then. No notice about another program's window appears while it is on. Windows Vista and later.

(no screenshot)

### kageant — destination of a key use

klink, kscp, ksftp and kitty.exe bind their agent connection to the server they connect to (`session-bind@openssh.com`). An OpenSSH client from 8.9 on - the Windows `ssh.exe` included - does the same. After the key exchange the client sends the server's host key, the session id and the server's signature over that id. kageant verifies the signature and keeps the binding for the connection. On a bound connection the key-use confirmation shows **Destination:** (the host name and the SHA256 fingerprint of the server's host key) and one **Forwarded via:** line per agent forwarding hop. The agent log writes `dest=` and `fwd=` on every signature, confirmation and refused request of a bound connection. Each binding is a record of its own: `ev="session-bind" result="accepted"`, `dest=`, `forwarding="yes"` or `"no"`. In the Windows Event Log (KiTTY++_Agent or Application log, source KiTTY++_agent) it is event ID 102.

The fingerprint is the verified part. The host names come from the KiTTY++ host-key store or, while kageant reads it, from OpenSSH's `%USERPROFILE%\.ssh\known_hosts` (plain entries: a hashed entry holds no name). A name from `known_hosts` is marked `(known_hosts)`. They are shown for orientation only. klink, kscp, ksftp and kitty.exe also send the name they connected to, right after the binding (`session-bind-host-v00@kapper.net`). That name comes first, marked `(client)`: the client's word, never verified and never used for a decision. kageant takes it only as a host name (RFC 1123) or an IPv4 or IPv6 address, so a look-alike or right-to-left character cannot make the confirmation or the Windows Hello prompt read as another server. kitty.exe and klink send only such a name. The port sent with it is used for one decision only: a port condition of an **All servers of a host CA** destination. The names the lookup finds follow when they differ from it, at most 5 names in all, then `+N` - for example `SHA256:WCvM... monitor.example.net (client) 192.0.2.21 +1`. An OpenSSH client sends no name: the lookup's names stand alone. Without a name the fingerprint stands alone.

A binding whose signature does not verify is refused and logged as a refused request with the reason. The login goes on. A binding signed with SHA-1 (`ssh-rsa` from an RSA host key, every `ssh-dss` signature) is refused the same way: the login goes on without a destination, so a key restricted to destinations is not used on it. An identical repeat of a binding is answered with success and adds nothing, as in OpenSSH's agent. A binding sent by window messages (WM_COPYDATA) is refused: every such request reaches the agent as the same client. A KiTTY++ login holds one agent connection: the binding first, then the key list and every signature. With agent forwarding, kitty.exe and klink bind each forwarded agent connection for forwarding (`forwarding="yes"`) before they relay it. A jump host's login binds a connection of its own to the jump host. The Terminal Window's Event Log shows the outcome ("Agent connection bound to host key ..." or "Agent connection not bound" with the reason). An agent without session-bind (PuTTY's Pageant, an older kageant) answers a failure. The login then goes on unbound. A key without destination rules behaves as before. A connection without a binding (PuTTY, older KiTTY++ versions, OpenSSH clients before 8.9) gets the confirmation as before.

**Keys restricted to destinations.** A key can be restricted to the servers it may log in to - OpenSSH's `ssh-add -h` (restrict-destination-v00@openssh.com), or kageant's own rule editor: **Key details > Restrict...**. The editor is a tree: each key with rules, its destinations below it (host, optional user, optional via host for use through a forwarded agent, forwarding allowed to the key's other destinations), the host keys of each looked up in the KiTTY++ host-key store, the CA store and, while kageant reads it, known_hosts and shown before OK. kageant then signs a login with the key only on a connection bound to one of those servers, with OpenSSH's checks: on a connection bound elsewhere the key is not even listed. A connection without a binding gets no signature from it. The rules follow the key by fingerprint and survive a restart (one DPAPI-encrypted file, `kageant-rules.dat`). A re-add with `-h` replaces them. A plain re-add keeps them. A refusal is event 104 with the reason. A rule file that cannot be read refuses every key instead of lifting the rules. **Add destination** offers two kinds: **Server or pattern**, and **All servers of a host CA** (a CA of the KiTTY++ CA store, no host name, no host key in the rule). In the rule editor a host name may be a pattern (`*.customer.com`, `*` also across dots) with one of two choices: **Fixed list: host keys known now** (the default: a snapshot of the keys stored under matching names) or **Checked at each login: any matching host** (at each login the names stored for the server's host key are matched: a new server works after its first host key prompt. The editor warns that a program running as the same Windows user that writes the host-key store, or known_hosts while kageant reads it, can widen the rule). The former choice **Host CA only** is gone: a rule file that still holds it loads, the destination matches no server, the editor refuses OK until it is changed or removed. Every rule shows its origin in the tree and in Key details: "Set by <program path>, <date time> (host keys looked up by that program)" for `ssh-add -h`, "Set in the rule editor", or "Origin not recorded" for a rule from an older rule file. While kageant reads known_hosts, a program's rule also shows "host keys as in known_hosts" or "host keys not in known_hosts: N of M". The editor accepts a pattern only with a fixed domain of two labels or more at its end (`*.customer.com`, not `*.com` or `customer.*`). `ssh-add -h` stays as in OpenSSH. On a connection bound for a login kageant lists the keys whose rules match the server by its host keys first, then those matched by a pattern, then the unrestricted keys, each group in the offer order. Key details lists the destinations, one per line, with the count on the first line. The key list draws a restricted key's row in the theme's info colour. On a bound login klink, kscp, ksftp and kitty.exe query kageant for the number of keys it held back (`withheld-keys-v00@kapper.net`). When that is not 0 they show "kageant: 1 key restricted to other servers was not offered." before the next authentication method, in the terminal and in the Terminal Window's Event Log. kageant gives that count only to a connection bound for a login, never through a forwarded agent. When the key list a program receives is empty because the rules left out every key kageant holds, kageant shows a notice once per agent connection: the program, the server and the reason, for example "ssh.exe got no key for web01." and "Every key kageant holds is restricted to other servers." It follows **Notify when a key is used**. The agent log records it as event 104 with result `no-key-offered`. kageant serves PuTTY's `list-extended`, `reencrypt` and `reencrypt-all` to its own window only: a remote host behind a forwarded agent cannot re-encrypt your keys. Programs read a key's state with `key-state-v00@kapper.net` (kitty.exe's reconnect wait does). The wire format of the kapper.net extensions: [docs/PROTOCOL-AGENT-KAPPER.md](docs/PROTOCOL-AGENT-KAPPER.md).

**kageant's command line as ssh-add.** `kageant -h web01 -h "jump01>deploy@web02" key.ppk` restricts the key files of the call to those destinations - the values of OpenSSH's `ssh-add -h`, a host also as `host:port`, the last host also a pattern (`*.customer.com`, a fixed list of the host keys known now). kageant looks up the host keys itself, as the rule editor does. A host without a host key adds no key and ends with exit code 1. A running kageant receives the keys with the destinations as `ssh-add -h` sends them, the rule's origin being kageant.exe. `kageant -d key.ppk` or `-d SHA256:...` removes a key from the running kageant, `-D` every key, under its policy as for any program. The reports go to the command prompt. `-h` no longer opens the help: `-help` does. For each key the command line adds, kageant reports the destination rules the rule file holds for it. `kageant -l` lists every key of kageant and of its rule file with its rules and their origins (the rule file alone when no kageant runs). `kageant -R key.ppk` removes every rule of a key, loaded or not, after a confirmation at the desktop (Windows Hello with **Confirmations require Windows Hello**). The two reach the running kageant as `rules-list-v00@kapper.net` and `rules-remove-v00@kapper.net`, refused through a forwarded agent. `rules-list-v00` is answered only to a process that runs from kageant's own program file. A key's rules stay in the rule file when it is removed: the notices of an add and a removal show the rules that apply or stay (not for the startup keys at kageant's start). The rule editor keeps a port typed with a host (`web01:2222`) and records every key whose rules its OK changed (event 116, the rules in `restrict`).

**All servers of a host CA.** A host CA signs the host keys of a fleet. The server sends its certificate in the key exchange. The client side holds only the CA's public key, in the KiTTY++ CA store: configuration box **Application > Security > Certificate Authorities**, or `kitty.exe -host-ca`. Creating the CA and signing host keys with their names: [docs/SSH-CERTIFICATES.md](docs/SSH-CERTIFICATES.md). Example: **Key details > Restrict... > Add destination > All servers of a host CA**, pick the CA under **CA:**, OK. At each login kageant reads that CA from the CA store - its key and its **Valid hosts** - and signs a login to a server with a certificate from that CA, valid now, with a name **Valid hosts** admits. A port condition in **Valid hosts** is checked against the port the client sends after its session-bind (`session-bind-host-v00@kapper.net`: KiTTY++'s kitty.exe, klink, kscp, ksftp). kageant cannot verify that port. For a client that sends none (OpenSSH's ssh.exe) a port condition is never met, negated or not (`*.example.com && port:22` admits nothing, `*.example.com || port:22` every name in `example.com`). **Ignore the port for clients that send none** under the CA (shown while **Valid hosts** has a port condition) drops the port conditions for such a client: `*.example.com && port:22` then admits every name in `example.com`. An expression of port conditions only admits nothing. A plain host key, another CA, an expired certificate, a name **Valid hosts** does not admit or a certificate without names gets no signature. Key details and the tree show `CA: <name> (Valid hosts: <expr>)`, with `, port ignored for clients that send none` after it when that box is ticked. The editor warns that a program running as this Windows user that edits the CA store can widen the rule. With `ssh-add -h` OpenSSH treats the certificate's name as the pattern and the rule's name as the text: `ssh-add -h "*.example.com"` does not cover `web.example.com`. List each server instead (`-h web.example.com -h srv01.example.com`). kageant checks `ssh-add -h` rules with PuTTY's certificate check: exact comparison of the names, a certificate without names valid for no host (OpenSSH 10.3). The kinds: **All servers of a host CA** for a CA fleet, **Fixed list: host keys known now** for known servers, **Checked at each login: any matching host** for customer servers without a CA (with its warning).

**A key's certificates.** A key and each OpenSSH certificate of it are separate entries in the agent (`ssh-add` adds both when the certificate file lies beside the key), but they sign with the same private key. Destination rules and **Confirm each use** belong to the private key: a certificate signs only where the key may, with the strictest confirmation set on any of them. The key list shows the key and its certificates as one row. Its **Certificate** column reads "certificate" or "2 certificates" while every one is valid, amber "expires in 3 days" for one that expires within 14 days, red "EXPIRED since <date>" or "valid from <date>" for one servers refuse, the most urgent first with "(+1)" for the others. Remove, Move up, Move down and dragging act on the key and every certificate of it. Key details lists each certificate: the CA's fingerprint, the principals, the validity, its status and its critical options. Several certificates each start with "Certificate N of M". Its **Fingerprints:** show SHA-256 and MD5, the forms including the certificate only where they differ from these. kageant checks the certificates shortly after keys are added or removed, once a day and after a resume from sleep: an amber notice for one that expires within 14 days, a red one that stays until clicked for one that is expired or not valid yet, each once per run, each on the agent log as event 141 (`ev="certificate"`). The rule editor's panel of a key with a certificate notes that the rules apply to the key and every certificate of it.

**OpenSSH's known_hosts, on opt-in.** kageant reads `%USERPROFILE%\.ssh\known_hosts` only while **Settings > Agent > Read the OpenSSH known_hosts file** is ticked (`[Agent] readknownhosts=yes`, default off). Off, kageant never opens the file. On, it gives host names for `dest=` / `fwd=` and the confirmation (marked `(known_hosts)`), keys for **Look up host keys** (plain, hashed and `@cert-authority` entries, source `known_hosts`) and names for **Checked at each login** destinations. A signature permitted only through such a name carries `reason="known_hosts"` in the agent log. KiTTY++ never writes the file.

**How to enable:** always on, nothing to configure. OpenSSH's known_hosts as a source: **Settings > Agent > Read the OpenSSH known_hosts file**.

(no screenshot)

### kageant — FIDO security keys

kageant holds security keys made with `ssh-keygen -t ed25519-sk` or
`-t ecdsa-sk`: `ssh-add id_ed25519_sk` adds one, the key list shows it as
*Ed25519 security key* or *NIST p256 security key*. The secret stays on the
device. For each signature kageant sends the request to the device through
Windows' security-key support (webauthn.dll, Windows 10 1903 or later).
Windows shows its prompt for the touch. A key made with
`-O verify-required` also requires the PIN. No kageant confirmation box
comes before it, whatever the confirmation
setting: the touch is the confirmation. A missing device, a cancelled
prompt or no touch within 60 seconds ends the request with the reason in
the agent's log. On older Windows kageant refuses to add such a key.
kageant also reads the key file itself: Add Key, its command line and the
startup keys take it, so the key is back after a restart. kageant prompts for
a passphrase on the file as for any key file.

kittygen creates such a key on the device: Parameters > **FIDO**, the type
(Ed25519 or NIST p256) and **PIN required (verify-required)**, then
Generate. Windows prompts for the touch and the PIN. Save private key
writes a PPK, which kageant loads like any key file. Conversions > Export
OpenSSH key writes the file for `ssh-add` and OpenSSH. The file holds no
secret: a passphrase only keeps a copy of the file from being used with the
device. On the command line: `kittygen-cli -t ed25519-sk` (or `ecdsa-sk`),
`--verify-required` for the PIN.

**[Full how-to →](docs/FIDO-KEYS.md)**: creating the key, the server side,
kageant, ssh-add, the same key on another PC, what the failures mean.

### Dark mode

KiTTY++'s windows follow a colour theme: the terminal window's title bar, border and scroll bar (its client area keeps the session's own colours), the configuration box and the dialogs around it, every kittygen window, and in kageant the key list, key details, the agent log and its record view, settings, About and the modal message boxes, the kscp transfer window, the host key dialog, and the popup menus of every program - right-click, Alt+Space, the launcher's and kageant's tray menus, kittygen's menus. The choice is **Follow the system** — the default, which tracks the Windows app-colour setting and changes with it while a window is open — or **Always light**, or **Always dark**. On Windows 11 the title bar is painted in the window's own colour rather than the system's, so it reads as part of the window instead of a band sitting on top of it.

It is **one setting for the whole suite**, not one per program: set it in any of them and all of them follow - **at once, in every open window**: configuration windows, Manage Sessions, the launcher, kageant, kittygen, and the frame and menus of open terminals, also those running as administrator. A portable copy and an installed one keep the setting in different places, so a change in one leaves the other as it is.

It only paints the WINDOWS elements. A terminal's own colours are a per-session setting and are left alone, so a dark KiTTY++ still opens each session in the colours that are set in the session's settings.

It needs **Windows 10 1809 or newer**, and Windows never gave Win32 dialogs a supported dark mode, so a few controls are drawn by hand — see [KNOWN-ISSUES.md](KNOWN-ISSUES.md).

The same round moved kageant's windows to **Segoe UI 9**, the Windows system font since Vista, in place of the 8pt shell font — which maps to Tahoma, and stopped being the system font in 2006. The settings dialog became four tabbed pages (*Agent*, *Security*, *Removable media*, *Log*) and reopens on the page you left it on. One consequence worth knowing: remembered column widths in the key list and the agent log are pixel counts measured against the old font, so they reset once and the columns size themselves to the new one.

**How to enable:** in **Application > KiTTY++ Settings > Appearance**, or in the kageant key-list window, **Settings…** → *Agent* tab → **Colour theme**. From **kitty.ini**: `[KiTTY] theme=system`, `light` or `dark`.

(no screenshot)

### Post-quantum key-exchange warning

When you connect to an SSH server, KiTTY++ checks whether the negotiated key-exchange algorithm is one of the post-quantum hybrid algorithms (mlkem768x25519-sha256, mlkem768nistp256-sha256, mlkem1024nistp384-sha384, sntrup761x25519-sha512 and its older name sntrup761x25519-sha512@openssh.com). If the server does not support any of these — which is common on older or unpatched servers — the key exchange falls back to a classical algorithm. KiTTY++ prints the warning of OpenSSH 10.1 and later at connection time, so you know the session is not protected against "store now, decrypt later" attacks:

```
** WARNING: connection is not using a post-quantum key exchange algorithm.
** This session may be vulnerable to "store now, decrypt later" attacks.
** The server may need to be upgraded. See https://openssh.com/pq.html
```

The terminal window shows it with a red "WARNING:". klink, kscp and ksftp write it to standard error, without colour codes. The Terminal Window's Event Log holds one line with the algorithm's name. A rekey that falls back from a post-quantum key exchange to a classical one writes OpenSSH's one line to the Terminal Window's Event Log only (a notable line: the badge on the terminal points to it), never to the terminal. The complete rules, the differences from OpenSSH and the Terrapin warning: the manual, Kex panel, "Post-quantum key exchange warning" and "Strict key exchange and the Terrapin warning". On by default.

**How to enable:** On by default. To turn it off: **Connection > SSH > Kex > Warn if Key Exchange is not post-quantum secure** (uncheck). The three-line warning appears once per session, after the first key exchange.

(no screenshot)

### Command-line key generator (kittygen-cli)

`kittygen-cli.exe` is a console-mode SSH key generator that brings the full `puttygen` CLI to Windows. The existing `kittygen.exe` is a GUI tool only; `kittygen-cli` lets you generate, convert, and inspect keys from a script, a CI pipeline, or any Windows console without opening a GUI window.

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

The full set of key types, output formats, and Argon2 KDF options from upstream PuTTY are all available. Run `kittygen-cli --help` for the complete list.

`kittygen-cli.exe` is included in the installer and the release ZIP alongside `kittygen.exe`. It does not have a Start-menu shortcut (it is a command-line tool; add it to your `PATH` for convenience).

(no screenshot)

### SSH certificates (user and host)

Instead of copying every public key into `authorized_keys` on every server, a **certification authority** signs your key once and each server is configured to trust that CA — with an expiry date and a list of principals attached. The same idea works in the other direction: a server whose host key carries a certificate is trusted from the first connection, so "the host key is not cached" stops happening on every new or rebuilt machine. KiTTY++ supports both halves.

A host certificate **without names** (signed without `ssh-keygen -n`) is valid for no host, as in OpenSSH 10.3: a CA can issue one by accident. A stolen one would let one server pose as any host. Such a server gets the host key prompt, and the Terminal Window's Event Log has the reason. Sign host keys with their names. The exception per CA, **Accept certificates without names (valid for every host in Valid hosts)** in the CA's record, is off by default and not recommended: it reopens that gap. kittygen's **Certificate info...**, `kittygen-cli -O cert-info` and **Add certificate to key** warn about a certificate without names. Details: [docs/SSH-CERTIFICATES.md](docs/SSH-CERTIFICATES.md).

**How to enable:** for your own key, **kittygen** > `Key` > **Add certificate to key** (the certificate is then carried inside the `.ppk`), or keep it as a separate file and point Configuration > **Connection > SSH > Auth > Credentials** > *"Certificate to use with the private key (optional)"* at it — the second is easier when certificates are short-lived, since renewing one is then a file drop with no key handling. From a script, `kittygen-cli --certificate <file>` does the same, and `kittygen-cli -O cert-info` prints what a certificate asserts. To trust a CA that signs **host** keys, use Configuration > **Application > Security > Certificate Authorities** (the *Configure host CAs* button on a session's Host keys panel brings you there; stored per user, and portable-mode friendly). The keys themselves are listed on **Application > Security > Host Keys**: host, type and bits, SHA256 fingerprint, first seen and last written, sortable by any column, narrowed by **Filter:** (host, port, type or fingerprint), following changes to the store while it is open, with the selected key's full details underneath, and **Copy**, **Delete** and **Verify** - which queries each host for its current key in the background (through `klink`, no login involved) and marks a **MISMATCH** in red. On a session's **Connection > SSH > Host keys** panel, **Scan/Edit** queries the host for every key type it has and lets you **Accept** a new key (a changed one only after a second question showing both fingerprints), **Delete stored** keys of that host, or **Pin** the presented fingerprints into the session's manual host keys. The same from a shell: `klink -scan [-t type,..] host[:port]` and `klink -knownhosts [host[:port]]`, with `-json` for scripts. On the command line, `-i <key.ppk> -cert <certificate>` works for `kitty.exe`, `klink.exe`, `kscp.exe` and `ksftp.exe`.

**[Full how-to, including the OpenSSH server side →](https://github.com/hknet/KiTTY/blob/kitty-0.85/docs/SSH-CERTIFICATES.md)** — certifying a key step by step, `TrustedUserCAKeys` / `AuthorizedPrincipalsFile`, host certificates, a throwaway local lab to try it all safely, and what the common failures mean.

(no screenshot)

### Port knocking

Port knocking lets you hide a server's SSH port behind a secret sequence of connection attempts, so the real service stays closed to anyone who doesn't know the pattern. KiTTY++ can send this knock sequence automatically just before it opens the actual connection, making it easy to reach servers that are otherwise locked down against attacks from the internet. You define the sequence as a comma-separated list, and KiTTY++ performs the knocks for you each time you connect.

**How to enable:** Configuration > **Connection** panel, *Port knocking sequence*: the knocks sent before the real connection is opened. The knocks take the connection's route: every address of the host without a proxy, otherwise through the session's proxy or SSH jump host. kscp, ksftp and klink knock the same way (`-knock`). Each knock and each failure is a line in the Terminal Window's Event Log.

The list is `port:protocol` entries (`tcp`, the default, or `udp`) separated by commas, spaces or semicolons, with `N:s` for a pause of up to 60 seconds: `2001:tcp, 1:s, 2002:udp`. A pause runs on a timer, so the window keeps working. Without a proxy every address of the host is knocked, IPv4 and IPv6. Through a proxy or an SSH jump host each TCP knock is a connection to the host's port through it. The proxy's answer decides whether the knock counts as sent. A UDP knock cannot go through a proxy: such a sequence is not sent. The session connects without knocks. An entry that is not valid, a range such as `2001-2005` included, or more than 64 entries stops the connection before the first knock: kitty.exe shows the reason in the terminal. kscp, ksftp and klink end with exit code 1. A failed or unanswered knock through a proxy, and a sequence not sent because of a UDP knock, show in the terminal too.

(no screenshot)

### Remote command as an SSH subsystem

The **Remote command** box (Connection > SSH) can start a server-side SSH **subsystem** instead of an ordinary command line — the same mechanism SFTP uses internally, now available for any subsystem a server offers, such as one declared with `Subsystem` in `sshd_config`. Tick **The command names a subsystem** underneath the box to send the command that way; the command still runs without a pty unless you also ask for one (Connection > SSH > TTY). klink has the equivalent switch on the command line: `-s`, which can be combined with `-t` for a pty.

**How to enable:** Configuration > **Connection > SSH**, tick **The command names a subsystem** below the Remote command box, or run klink with `-s` (add `-t` for a pty).

(no screenshot)

### Reconnect by failure condition

A failed reconnect attempt is classified by how far it got; each condition has its own action. Built so auto-reconnect never feeds fail2ban (hknet/KiTTY#66). Each decision is in the Terminal Window's Event Log with the error text.

| Condition | Default | Why |
|---|---|---|
| Name does not resolve | keep retrying | the server never sees it |
| No TCP connection (refused, timeout, unreachable) | keep retrying | sshd logs nothing |
| Closed before login (banner, key exchange) | retry 3 times | sshd logs `[preauth]` |
| Agent key locked | wait for unlock | no server contact; agent checked locally every 5 s, one attempt once usable |
| Login prompt not answered (or cancelled) | stop | nobody at the keyboard |
| No agent, no key (no agent key, no key or certificate file, no GSSAPI on offer) | stop | nothing to log in with |
| Closed during login | retry once | PAM/LDAP timeout, sshd restart |
| Login refused | stop | retrying = fail2ban |
| Not recognised | retry once | the Terminal Window's Event Log requests a report |

Retries back off: *Wait between reconnect attempts*, times *Backoff factor* per retry (1 = fixed, default 2, up to 10), up to *Max retry timer* (default 300 s) - a cap on the wait, not on the attempts: `retry` goes on until a login succeeds or the window is closed. Every row offers every action; the defaults are the advice. A login resets all counts. A session that was logged in and drops still reconnects right away.

**How to enable:** Application > KiTTY++ Settings > **Reconnect & Prompts**, group Reconnect, *When reconnecting fails* (kitty.ini `[KiTTY]` `reconnectmaxdelay`, `reconnectbackoff`, `reconnectdns` … `reconnectother`: `retry` / `3` / `1` / `stop` / `wait`). Per session: Connection > *Retries after a failed login*: `never` stops the login rows (closed before/during login, refused, not recognised) for that server.

(no screenshot)

### Proxy choice

When you regularly reach hosts through a bastion, jump server, or a corporate HTTP/SOCKS proxy, Proxy choice saves you from setting up the same proxy by hand for every session. You define your proxies once as reusable **named proxies**, then use one of two controls: the **Proxy override options** dropdown in the Session panel amends the *next connection only* and never writes anything into the session, while **Load into this window** on the Connection/Proxy panel adopts a preset into the settings you are editing, so a Save keeps it. The caption of the dropdown changes to **PROXY OVERRIDE ACTIVE** in bold red whenever the choice would make the connection differ from what the stored session holds — including picking *No proxy* for a session that has one. This is handy when you keep a SOCKS proxy open on a bastion (for example via a dynamic port forward), or route through a company HTTP proxy, and don't want to re-enter it on the Connection/Proxy panel every time.

Named proxies are managed from a built-in editor — an **Edit** button sits next to the dropdown, and on the Connection/Proxy panel — where you create, edit, and delete definitions with the full set of proxy settings: type, host, port, username/password, the command for Telnet/Local types, excluded hosts, DNS-at-proxy, and diagnostics. Each proxy's password is **encrypted at rest** exactly like a session password (Windows DPAPI in the registry, or your master password in portable mode), and is decrypted only when a session that uses the proxy actually connects.

A named proxy can also be an **SSH jump host**: pick one of the *SSH jump host* types in the editor and KiTTY++ opens a real SSH connection to that host and tunnels the session through it (the equivalent of OpenSSH's `ProxyJump`). The three variants differ in *how* the tunnel is made on the jump host:

- **SSH jump host (port forwarding)** — the normal choice. After logging in to the jump host, KiTTY++ requests a standard forwarded connection from its SSH server to the destination (a `direct-tcpip` channel, like `ssh -J` / `plink -nc`). Nothing is executed on the jump host, so it works even for restricted accounts with no shell — but the server must allow port forwarding.
- **SSH jump host (execute a command)** — for jump hosts where port forwarding is disabled but you can run programs: KiTTY++ logs in, runs the command from the *Command* field on the jump host, and uses that command's input/output as the tunnel. `%host` and `%port` in the command are replaced by the real destination, e.g. `nc %host %port` or `socat - TCP:%host:%port`.
- **SSH jump host (invoke a subsystem)** — like *execute a command*, but starts a named SSH **subsystem** (the *Command* field holds the subsystem name) instead of a shell command. Only useful when the jump host's sshd is configured with a dedicated forwarding subsystem; if you don't know you need this, you don't.

**Leaving the proxy password empty is normal for an SSH jump host** — the jump connection then authenticates like any other SSH session: keys loaded in **kageant** are tried automatically, then a private key file, and only if none of that works is a password requested at connect time. The jump host's host key is checked and cached like any other host's: unknown on first contact, you get the usual new-key question and the key goes into the host-key cache, after which it is verified silently and a changed key is refused. What pins it in advance depends on how the jump host is defined: the **target** session's *manual host keys* apply to the destination only; a jump host given as a **saved session** brings that session's own manual host keys (and its key file and agent settings); a jump host given as a plain **hostname** has no pins and relies on the cache. A run without a window for the question - klink, kscp, ksftp, a hidden start - aborts an unknown jump host rather than accept it. (For the non-SSH types the empty password behaves differently: an HTTP or SOCKS5 proxy requests credentials only *after* it has rejected the anonymous attempt.)

**Where the jump host's settings come from.** Unlike OpenSSH's `ProxyJump`, the jump connection does *not* inherit the target session's settings — KiTTY++ loads a separate configuration for it, and which one depends on how the proxy was defined:

- **A named proxy states what its Name indicates** — the *.. this is ..* setting in the editor, beside the Name/IP field. *A hostname or IP-address* uses your **Default Settings** with the proxy's own host, port, username and password applied on top. *Possibly the name of a saved session* keeps PuTTY's rule, where a Host matching a saved session loads that entire session as the jump configuration. A proxy that states neither follows `[KiTTY] namedproxy=` in kitty.ini, which is `sessionorhostname` — PuTTY's behaviour, and the default — unless you set it to `hostname`. The choice exists because the old rule is invisible when it fires: a jump host that happens to share a name with a saved session drags that session's own proxy in with it, so an SSH jump can silently run through an unrelated HTTP proxy. The Terminal Window's Event Log records which reading was used on every connection.
- **A host typed by hand on the Connection/Proxy panel** keeps the upstream PuTTY behaviour: if it matches the name of one of your **saved sessions**, that whole session is used — its private-key file, username, port, agent setting and its own proxy — otherwise it is a bare hostname and Default Settings apply.

Either way, agent authentication to the jump host follows the *Attempt authentication using kageant* checkbox (Connection → SSH → Auth) of *that* configuration, not of the target session. So if the jump host needs a specific private key rather than an agent key, save a session for it and type that session's name as the proxy host by hand.

**Multiple jump hops.** There is no comma-separated jump list; chain instead. Because a hand-typed proxy host that matches a saved session inherits *that* session's proxy too, you can reach `A → B → C` by giving session C a proxy whose host is the saved session B, whose own proxy points at A. The chain is **bounded at 5 hops** so that a chain which loops back on itself fails with an error stating the limit instead of hanging; raise or lower it with `[KiTTY] proxychainmax=` in kitty.ini. Each link is written to the Terminal Window's Event Log as `proxy chain link N: host port`.

<img src="docs/features/img/config_proxyeditor.png" width="585" height="468" alt="Named proxy editor">

**How to enable:** The dropdown appears automatically once you have any named proxy defined — click **Edit** beside it (which opens the editor on the definition currently selected) or the button on the Connection/Proxy panel to add one. Pick it from the Session panel to override the next connection only, or use **Load into this window** on the Connection/Proxy panel to make it part of the session; that one requires a confirmation first, listing everything it replaces (including the username and password), and warns in red when the session has *Save settings on exit* enabled and the change would therefore persist without an explicit Save. To force the dropdown always on or off, set `[ConfigBox]` `proxyselection=yes` (or `no`) in kitty.ini; the default is `auto`.

<img src="docs/features/img/config_proxychoice.jpg" width="585" height="497" alt="Proxy choice">

### Workplace proxy mode

Some days the proxy is not a property of any session — it is a fact about where you are sitting. At a customer site, on a VPN, or in a hotel, *everything* has to go through one local proxy, and editing every session to that effect (and then remembering to undo it) is the wrong shape of work.

Workplace proxy mode is that switch. Pick one of your named proxies and the time it stays on, and until it is switched off **every** connection KiTTY++ makes goes through it — from the configuration box, the launcher, a desktop shortcut, an `ssh://` link or an auto-reconnect — whatever each session stores. **No session is modified**, so there is nothing to undo afterwards.

**Switching it on and off.** *Application → Workplace Proxy* is the switch's own settings page, separate from the Proxy panel because it is not a setting of the session in front of you: choose the proxy, choose *Switch off after* (1, 2, 4, 8 or 12 hours, or only when the launcher exits) and press **Switch on**. The launcher's tray menu does the same in one click, using the proxy and duration you chose last. Either place can switch it off again.

**How it ends.** The mode is held by the session launcher: switch it off yourself, let the time run out, or stop the launcher — logging off, shutting down or killing it all end the mode, and nothing is left behind to surprise you tomorrow. A launcher that KiTTY++ started only to hold the mode closes again when the mode ends, unless you set `[Launcher] exitwithworkplace=no`; a launcher you started yourself always stays.

**Seeing it.** A window whose connection really went through the proxy shows a dark green frame and `⇄ workplace proxy` in its title, for as long as that connection lives. This describes the *connection*, not the mode: a window that was already open when you switched the mode on is not going through it and shows nothing, and one that is keeps showing it even after the mode ends, because a connection that is already established cannot be re-routed. The launcher's tooltip shows the proxy and the time left, and a notice near the clock reports when the mode goes on, off, or times out — once each, never on every start. Only the timeout notice offers to switch it back on; if you switched it off yourself, KiTTY++ assumes you meant it.

**When the proxy stops answering** — usually because you have left the place it belongs to — the failed connection offers to take you to *Application → Workplace Proxy*, where you can switch the mode off or point it somewhere else. It does not switch anything off for you.

**How to enable:** define at least one named proxy (above), then *Application → Workplace Proxy* → **Switch on**, or the launcher's tray menu. The duration notice can be lengthened with `[Launcher] proxynoticeseconds=` in kitty.ini.

<img src="docs/features/img/config_workplace.jpg" width="585" height="497" alt="Workplace proxy mode">

### SSH handler (URL/OS integration)

KiTTY++ can register itself with Windows as the program that opens **ssh://**, **telnet://** and **kitty://** links. Once registered, clicking such a link in a browser, a mail client or any other application launches KiTTY++ and connects. That makes it easy to publish clickable connection links on intranet pages or in documentation, so colleagues can start a session with a single click.

`ssh://[user@]host[:port]` connects to a host — a trailing path is ignored, so a link copied from anywhere still works — and `kitty://<session name>` opens one of your saved sessions. Both forms work on the command line too, registered or not: `kitty.exe ssh://server.example.com` is a valid way to start KiTTY++. A password given inside a URL (`ssh://user:password@host`) logs in like `-pw`'s and is overwritten in the command line once read, so a task list shows `ssh://user:****@host`. That shortens its exposure to the moment of the start; a log of process starts and the browser's history still hold it.

**A link can open a saved session** (`urlsessions=yes`, *Application → KiTTY++ Settings → System → Session Integration* → **Open links with: A matching saved session**). A session matches when its Host Name - or its own name, the folder ignored - equals the link's host, its protocol is the link's (`ssh://` SSH, `telnet://` Telnet), its port equals the link's (22 / 23 when the link has none), and it stores the link's user or none. A session saved with another user never matches. One match opens with all its settings; several put up a list to choose from, and Cancel opens nothing; none opens on Default Settings as before. The link's user and password apply to the session found for that connection only - a link with only the host logs in with the session's stored user and password, which go only to the host and port they were saved for. Nothing is written to the store.

A `kitty://` link identifies a session the way `-load` does. It can carry the folder path, with `/` as the separator: `kitty://Linux/web/srv01` opens `Linux\web\srv01`. A bare name such as `kitty://srv01` opens the session of exactly that name at the top level, or else the one session of that name in any folder, so a link keeps working after the session moves into a folder. A name that exists in more than one folder opens nothing and shows the matching paths. Links are percent-decoded: a session name containing `%` is written `%25` in a link, a space `%20`.

**How to enable:** run **`kitty.exe -sshhandler`**. As administrator it registers for everyone on the machine; run normally it registers for your account, and the machine-wide installation requests the rights itself. A protocol another program already opens is **reported and left alone** — add `-force` to take it over, and the report then shows the `reg` command that puts the old setting back, having exported it first.

Registering also adds KiTTY++ to Windows' Default apps. If another program claims `ssh://` there, choose KiTTY++ under Settings > Default apps: Windows lets only you make that choice. With `-yes`, an unattended run from a script or installer, the programs that claim the links are listed without opening Settings.

| Option | Effect |
|---|---|
| `-force` | also take over protocols another program opens (the previous setting is exported first) |
| `-user` | register for your account, without requesting administrator rights |
| `-yes` | skip the question a portable KiTTY++ puts up before writing to the registry |
| `-puttyurl` | also register **putty://**, classic KiTTY's name for `kitty://` (read either way) |
| `-uninstall` | remove the handlers again — only ones that point at a KiTTY |

A **portable** KiTTY++ puts up a question before writing anything: a registration outlives the copy that made it, and then points at a program that is no longer there.

(no screenshot)

---

### Applications: the programs that travel with the install, checked

**Application > Security > Applications** lists the KiTTY++ program files that sit beside the running program and shows for each whether it checks out. Two checks exist, and a file is judged by the ones it carries: the release stamp (a signed hash inside the file, verified with the release's public key compiled into this build; the signing key is destroyed when the release is made) and the Authenticode signature (verified by Windows against the publisher). The rule is the one the programs already apply when they start each other: whatever this KiTTY++ carries, every file beside it must carry too. A red row is a file that was changed, is signed by someone else, lacks a check this build has, or is another version; a grey one is a file nothing here could judge. Programs in the folder that are not KiTTY++'s are counted and listed, not judged. A click on a row gives the path, size, version, signer, hash and the reason; Copy puts the table on the clipboard. Every red row also goes to the Windows Event Log (Application log, source KiTTY++) as event 905.

**How to enable:** always on; the panel checks as it opens.

(no screenshot)

### Warning when an unverified agent serves your keys

An SSH agent holds your private keys and signs with them on request, and any program can offer to be that agent: it is a named pipe, and whoever gets there first answers. A program that puts itself in that position sees every key request KiTTY++ makes.

A signed KiTTY++ checks who is answering before its first request leaves, on the named pipe and through the old Pageant window alike. It checks again whenever another program answers later, also for the requests a server sends through agent forwarding. It warns you when the agent is not a signed build it recognises. It also warns when it cannot check that program at all. klink, kscp and ksftp make the same check and write the warning to standard error. Windows XP cannot verify the SHA-256 signature: there the integrity stamp of the release decides. The owner of the Pageant window stands for the pipe's server there. That is not a claim that the agent is malicious — a self-built kageant, or another agent you chose, is unverified too — it is KiTTY++ showing you *who* it is about to hand a signing request to, at the moment it matters.

Turn the warning off if you deliberately use an agent that cannot be verified and are tired of the warning; leave it on otherwise.

**How to enable:** **Application > Security**, *"Warn when an unverified agent serves the keys"*. Stored per installation (`[KiTTY] verifyagent` in `kitty.ini`), not per session.

(no screenshot)

### Busy agent pipe: a set wait, never window messages

When every instance of the SSH agent's pipe is taken, a terminal window, klink, kscp and ksftp wait up to a set time for one to come free (default 5 seconds, 0 to 60). Then the agent request fails with the line "SSH agent pipe busy: no answer within N s", in the Terminal Window's Event Log (the window shows it) and on standard error of the console tools. A request to an agent with a pipe never falls back to window messages: kageant refuses those by default. Window messages are used only where no pipe exists at all (Pageant before 0.75).

**Agent pipes only.** *"Use window messages when no agent pipe exists (Pageant before 0.75): logins and agent forwarding"* (`[KiTTY] agentwmcopydata`, on by default, also a Group Policy) switched off: the terminal, klink, kscp and ksftp use agent pipes only. A program that holds only the "Pageant" window then counts as no agent. When such a window is there, the Terminal Window's Event Log and the `-v` output of klink, kscp and ksftp show one line. kageant's forwarding to other agents is not affected.

**Refuse weak algorithms.** *"Algorithms below the warning line:"* (`[KiTTY] weakcrypto`, `prompt` by default, also a Group Policy) set to *Refuse*: where a connection would use an algorithm below the warning line of the session's Kex, Host keys or Cipher list, or is open to the Terrapin attack, the terminal, klink, kscp and ksftp end it instead of prompting. The Terminal Window's Event Log and standard error of the console tools show the reason (`Refused: ... (weakcrypto=refuse)`). The lists are per session, so this setting is how an administrator keeps users from accepting weak algorithms.

**How to enable:** **Application > Security**, group *SSH key authentication*, *"Busy agent pipe: wait up to, in seconds (0 = no wait)"*. Stored per installation (`[KiTTY] agentpipewait` in `kitty.ini`). The Group Policy "Busy agent pipe: maximum wait (seconds)" sets it for every user.

(no screenshot)

### Trusted agents: foreign SSH agents an administrator accepts

**Application > Security > Trusted Agents** lists the foreign agents (Bitwarden, KeeAgent, gpg-agent, stock Pageant) that the terminal, klink, kscp and ksftp accept without the warning above. An entry is the signer and the issuing CA of the program's Authenticode signature plus the `OriginalFilename` of its version resource. The signature covers that resource: a renamed copy of another program of the same signer does not match. An unsigned program is entered by its SHA-256 (each update needs a new entry). The registry value of an entry carries the program's path as its name (`agent: C:\Program Files\GnuPG\bin\gpg-agent.exe`): the list shows the file name, the line under it the path and the full hash of the selected entry. The panel shows the agent that serves now; *Trust this agent...* adds it, *Remove...* takes the selected entries out (one Windows prompt).

The list is stored where only an administrator writes: `HKLM\Software\kapper.net\KiTTY++\TrustedAgents`, and the same subkey of the Group Policy key under HKLM or HKCU. Both buttons need administrator rights. The elevated copy reads the program itself and shows the entry before it stores it. The user's own store is never read for the list: any program the user runs could write there. A trusted agent writes the information record 228 (328 for the console tools) to the Windows Event Log instead of the warning.

**How to enable:** **Application > Security > Trusted Agents**, *"Trust this agent..."* (administrator rights), or the Group Policy list *"Trusted agents and pipe clients"* (`docs/GROUP-POLICY.md`).

(no screenshot)

### kageant pipe clients: KiTTY++ programs and trusted programs only

By default kageant serves every program of the user on its pipes. **kageant > Settings > Clients**, *"Pipe clients"*, narrows that to KiTTY++'s own programs (by their signature, or the integrity stamp of a 32-bit release) and the trusted list's entries with the role `client`. Every other program is refused on every pipe kageant serves - its own, the Windows OpenSSH agent pipe, the additional named pipe - before its first request, also a program whose file kageant cannot read. The page lists the programs refused since kageant started; *"Trust..."* gives the selected one an entry with the role `client`. The first refusal of a program writes agent log record 163 and shows a notice that opens the page. Requests by window messages keep their own setting.

The setting (`pipeclients`) and the list live in the machine key `HKLM\Software\kapper.net\KiTTY++` or a policy key: both buttons need administrator rights, and the elevated kageant shows a confirmation first. kageant reads them at every new connection, without a restart. Every program without an entry stops working in this mode: Windows' `ssh.exe` and `ssh-add`, git, WinSCP, FileZilla, scripts, the WSL relay. Windows' own OpenSSH binaries carry no signature of their own: their entry is the SHA-256, and a Windows update of OpenSSH needs a new one. Windows XP does not report the program of a pipe client: there the setting is not offered and kageant serves every program.

**How to enable:** **kageant > Settings > Clients**, *"Change..."* (administrator rights), or the Group Policy *"Serve only KiTTY++ programs and trusted programs"* (`pipeclients` = `trusted`) with the list *"Trusted agents and pipe clients"* (`docs/GROUP-POLICY.md`).

(no screenshot)

## Technical features

### Automatic command

KiTTY++ can send a command to the server automatically as soon as a Telnet or SSH connection is established, saving you from typing the same startup command every time you log in. You can send several commands at once by separating them with the two characters `\n`. A few special sequences let you pace the input: `\p` waits one second (repeat it for longer pauses), `\s05` pauses for five seconds (use any value), and `\\` sends a literal backslash.

Three `kitty.ini` `[KiTTY]` settings fine-tune the timing: **initdelay** — seconds before the first automatic send after the connection opens (default 2.0); **commanddelay** — seconds between two lines of the command script (default 0.05 = 50 ms); and **bcdelay** — milliseconds between each *character*, default 0 = off. `bcdelay` is the one to reach for when a host drops characters that arrive too fast (serial consoles, slow embedded devices): set e.g. `bcdelay=3` and it paces every automatic keyboard send — autocommand, login scripts, user commands, and the send-text boxes. The text is typed from a timer in steps: the pauses and the character delay are timer intervals, so the window keeps working while a long text is typed.

**How to enable:** Configuration > **Connection > Login > Auto-command**: a command sent to the server automatically right after login. The delay before the first send is `initdelay` (seconds, default 2.0) in the kitty.ini `[KiTTY]` section — raise it for hosts that are slow to present their prompt; the delay between subsequent lines is `commanddelay`.

<img src="docs/features/img/config_autocommand.jpg" width="585" height="497" alt="Automatic command">

### Force CR/LF on the Enter key

By default, pressing Enter sends a single carriage return to the remote host. In some situations it's useful to send a full CR+LF line ending instead, which is what certain servers and devices expect to recognise the end of a line. This option lets you force that behaviour so your input is interpreted correctly.

**How to enable:** Tick **Terminal > 'Enter key sends CR LF'** (session key `EnterSendsCrLf`). When on, pressing Enter sends CR+LF instead of CR only — for servers that need both.

<img src="docs/features/img/config_forcecrlf.jpg" width="585" height="497" alt="Force CR/LF on the Enter key">

### Run a locally saved script on a remote session

KiTTY++ can take a script file stored on your local PC and replay its contents into the currently connected remote session. The lines from the file are sent to the remote machine as if you had typed them yourself, so you can automate repetitive command sequences without retyping them each time. This is handy for setup routines, repeated diagnostics, or any series of commands you run often on a server.

**How to enable:** Use the scripting menu / Session > Scripting to play a locally stored script line-by-line into the active remote session.

(no screenshot)

### Session logging with timestamps

KiTTY++ writes a session's output to a log file, and can stamp every logged line with the time it was written — which is what turns a log from a transcript into something you can correlate with a ticket, a monitoring alert or another machine's log.

The stamp is a **strftime** pattern, so you choose the layout: `%Y-%m-%d %H:%M:%S ` gives `2026-08-12 15:31:55 `, and `%d.%m.%Y %H:%M:%S: ` gives `12.08.2026 15:31:55: `. In addition to the standard strftime codes, **`%f`** inserts milliseconds. **Leave the field empty and no timestamps are written** — logs look exactly as they did before, so nothing changes unless you ask for it.

The **log file name** takes its own substitutions, which is how you keep one file per host or per day instead of overwriting a single file: **`&H`** host name, **`&P`** port, **`&Y` `&M` `&D`** year/month/day, **`&T`** time as HHMMSS, and `&&` for a literal `&`. So `kitty_&H_&Y&M&D.log` becomes `kitty_server1_20260812.log`. Characters that are illegal in a Windows file name are replaced automatically, so an IPv6 address in `&H` cannot produce an unusable name.

The default name is `%APPDATA%\KiTTY++\logs\&H\&Y-&M-&D.log` — a folder per host, a file per day; where the settings travel with the program (a folder store, `savemode=file`, the portable build) it is `%KITTYPP_DIR%\logs\&H\&Y-&M-&D.log`, beside the program. **Missing folders of the path are created** when the log opens (the Terminal Window's Event Log records the first one created), so a per-host folder like `&H` works from the first connection. A `%VAR%` the machine does not have creates nothing; the error then shows the path with the variable's name.

Timestamps apply to the session logs — *Printable output* and *All session output*. The SSH packet and raw-data logs are deliberately left alone: they already timestamp every record in their own format, which other tools parse.

If you would rather not learn strftime to try it, the button under the field fills in a sensible pattern; press it again to clear it. Its label always shows which of the two it will do.

**Rotation.** A new log file starts when the log file name changes, at most every N seconds (*New log file at most every*). A name with `&T` gets a new file every N seconds. A name with a date only, as `kitty_&H_&Y&M&D.log`, switches within a minute after midnight. A name without date or time switches rotation off, with one line in the Terminal Window's Event Log: reopening the same name would overwrite the log.

**Deleting old logs.** A time-varying name leaves a new file behind every day or every rotation, so two settings under the rotation row trim them per session, the way journald trims its journal: *Delete logs after N days* removes this session's logs last written more than N days ago, and *Keep logsize below N MB* removes the oldest until their total is under the cap (`0` = off for both). Only files the log name could have produced are touched — the date and time codes become digits, `&H` and `&P` any text, so `kitty_&H_&Y&M&D.log` looks for `kitty_*_????????.log` — in the log's own folder, never a subfolder. A name with no `&Y` `&M` `&D` `&T` in it deletes nothing, and neither the log being written nor a file another program has open is ever removed. It runs before the log opens and after it closes, never on a timer. Deletion is permanent. Each run that deleted anything is event 901 (count, size, rule, pattern) in the Windows Event Log (Application log, source KiTTY++). While the session is there, a line with the same counts goes to the Terminal Window's Event Log. Note that `&H` matches any host: two sessions logging to the same folder under the same name pattern share one retention budget.

**Reading the log while you work.** The window menu's **Tools** section opens the log this session is writing, in whatever your system opens `.log` files with — no hunting for the file, and it works with a rotating name, where the "current" file changes through the day. Next to it is an item that either clears the log or starts a new one, and shows which: with a fixed file name it can only empty the file, with a time-varying name it starts a fresh one and keeps the old.

Both can be given keys in `kitty.ini`, which is worth doing if you check logs often:

```ini
[Shortcuts]
; open this session's log file
openlogfile={CONTROL}{SHIFT}L
; show the Terminal Window's Event Log
eventlog={CONTROL}{SHIFT}E
```

**A log file that already exists, with nobody at the desktop** (a service, a scheduled task that runs whether a user is logged on or not): the session logs nothing instead of waiting on a question nobody sees. Event 907 with the log file goes to the Windows Event Log (Application log, source KiTTY++). Session > Logging > "What to do if the log file already exists", `-logoverwrite` or `-logappend` set the choice beforehand.

**How to enable:** **Session > Logging**. Choose what to log, set *Log file name*, then put your pattern in *Timestamp (strftime format)* — or press the button beneath it. For rotation, set *New log file at most every* and put a date or time code in the file name.

(no screenshot)

### Windows Event Log

Sessions (kitty.exe), the console tools (klink, kscp, ksftp), kittygen and kittygen-cli, and the agent kageant can write what they do to the Windows Event Log: session opened and closed, host key, login and each refused login attempt (jump hosts and proxies included), the proxy a connection went through, every transferred file, keys generated and saved, and every change to the agent's keys. One event ID per kind of record, every field its own insertion string - filterable in Event Viewer and forwardable with Windows Event Forwarding - and each record with the Windows account that wrote it. With the system MSI the records go to the logs `KiTTY++_Session` and `KiTTY++_Agent`; without it, to the Application log. KiTTY++ sends no syslog itself.

Setup, the logs, read access and forwarding: [docs/WINDOWS-EVENT-LOG.md](docs/WINDOWS-EVENT-LOG.md). Every event ID with its fields: [docs/EVENT-IDS.md](docs/EVENT-IDS.md).

**kageant's agent log is a signed chain.** Every line of the agent log file carries `seq`, `prev` (the SHA-256 of the line before it) and `sig`, an Ed25519 signature with a key kageant makes at its start and holds in memory only. A changed, deleted, swapped or added line breaks the chain. Anchor records (event ID 171) put the run's public key and the chain head into the Windows Event Log with every destination, the file alone included. Every agent event ends with `seq`, `sig`, `ts` and `prev`, so each one can be checked from the Windows Event Log alone. `kageant -verifylog <file>` or **Verify** in the agent log window checks the file, its rotated generations and the events against the anchors (exit code 0 intact, 1 broken, 2 cannot verify). `-anchors <file.evtx>` reads the anchors from an exported log. A record repeating the one before it is counted, not written again: one record (event ID 172) holds the count.

**How to enable:** **Application > Security**, group **Windows Event Log**: *kitty.exe sessions*, *klink, kscp, ksftp*, *kittygen* (`[KiTTY] sessioneventlog`, `clieventlog`, `kittygeneventlog`, off by default); **KiTTY++ Event Viewer** there opens Event Viewer on the suite's records. kageant: **Settings > Log > Destination** (`[Agent] agentlogsink=file|eventlog|both`; with the system MSI installed the default is both).

(no screenshot)

### Standard output to the clipboard

KiTTY++ can route a session's terminal output straight into the Windows clipboard. By treating the clipboard as a kind of printer, you can capture the result of any remote command and paste it directly into another Windows application, with no manual selecting or copying. It's a handy way to grab a directory listing, a config file, or any command output and reuse it locally.

**How to enable:** Pick **'Windows clipboard'** as the printer in **Terminal > printing** (or tick *Print to clipboard*). Then send terminal output to the clipboard with the ANSI printer-controller sequence: `printf '\e[5i'; cat file; printf '\e[4i'`.

<img src="docs/features/img/StdoutToClipboard.png" width="585" height="432" alt="Remote-controlled printing to the Windows clipboard">

### Restricted process ACL (-restrict-acl)

Inherited from PuTTY: starting KiTTY++ with the `-restrict-acl` command-line option locks down the Windows process ACL, so other programs running under the same user account cannot open the KiTTY++ process (for example to read its memory, which holds session passwords while connected). Every window KiTTY++ spawns from such a process — sessions started from the configuration box, duplicates, "open new with current settings" — inherits the restriction. `kageant` and `kittygen` accept the option too. Be aware of the trade-offs before enabling it: the lockdown also blocks legitimate same-user tooling such as screen readers and other accessibility or automation software, and during an in-place MSI upgrade the Windows Restart Manager cannot inspect restricted windows, so the installer reports *"a critical application holds files in use"*, offers no close-and-restart handling and simply closes the windows. Up to and including 0.84.1.60, sessions spawned from the configuration box ran with this restriction unintentionally — always, regardless of options; since 0.84.1.61 it applies only when requested.

**How to enable:** off by default, and there are two ways to turn it on.

Per shortcut, add `-restrict-acl` to the command line, typically in your shortcut target: `"C:\Program Files\KiTTY\kitty.exe" -restrict-acl` (with the launcher: `kitty.exe -restrict-acl -launcher`).

**How to tell it is actually on.** Failing to *apply* the ACL is loud — KiTTY++ reports it and exits rather than run unprotected — but a setting that is never read is silent, and `kitty.ini` has several candidate locations, so it used to be possible to believe you were hardened when you were not. A restricted process now shows it, in the places you already look:

- the **window title** carries `(RESTRICTED)`, beside `(PROTECTED)`, `(ONTOP)` and `(BROADCAST)` (needs `wintitle=yes`, the default);
- the **configuration box** title carries it too, which is what you see when you start KiTTY++ without a session;
- the **About box** of both KiTTY++ and `kageant` states it in words;
- the **tray tooltips** of `kageant` and of the launcher show `(RESTRICTED)`.

All of them report the process's real state, not the setting, so a `-restrict-acl` shortcut, an inherited restriction and `restrictacl=yes` all show identically. It means "this process's ACL is locked down" — nothing wider. `kittygen` never shows it, because it does not read the `kitty.ini` key.

Globally, tick **Application > Security > Hardening > Restrict access to KiTTY++ processes (restrictacl)**, or put `restrictacl=yes` in the `[KiTTY]` section of your `kitty.ini`. That applies the restriction to every KiTTY++ process that reads the file, so you do not have to edit each shortcut target, and it is applied early in startup — before the command-line switch would be. **`kageant` honours the same key**, so the process that actually holds your loaded private keys is covered by the one setting; it applies the ACL at the top of its startup, before any key is loaded. `kittygen` does not read it — pass it `-restrict-acl` if you want it hardened. `yes` is the only value that does anything: a process cannot un-restrict itself, so `restrictacl=no` does not lift a restriction that `-restrict-acl` or a parent window already applied. If the ACL cannot be applied, KiTTY++ reports the error and exits rather than run unprotected — the same fail-closed behaviour as the switch.

Unlike most `[KiTTY]` settings, `restrictacl` is never read from the user's registry: a leftover value there would silently cancel the `restrictacl=yes` you wrote in the file. Precedence: a mandatory Group Policy, then the machine lock (**Lock for all users...** next to the check box, `HKLM\Software\kapper.net\KiTTY++`, for all users of the computer), then `kitty.ini`, then a recommended policy. The policy and the machine lock are described in [docs/GROUP-POLICY.md](docs/GROUP-POLICY.md#the-machine-lock-for-restrictacl).

Note that enabling it globally also applies the upgrade trade-off above to every window: an in-place MSI upgrade will close your sessions without reopening them, because the Restart Manager cannot inspect a restricted process.

(no screenshot)

---

### Send text to every window (broadcast)

One KiTTY++ can type into the others. `kitty.exe -sendcmd "uptime"` sends that text
to every KiTTY++ window that is listening, and `/command uptime` in the commands
console does the same from inside a session — useful when the same line has to go
to a dozen machines you already have open.

The text is **typed into the session, exactly as if you had typed it**. It is not
run as an internal KiTTY++ command: `-sendcmd "/delreg"` puts those characters in
front of the remote shell, it does not delete anything locally.

Because anything running under your account could send the same message, a
broadcast has to get past four gates before a window accepts it, and every
refusal is written to that Terminal Window's Event Log with the reason:

1. **The sender identifies its group.** Messages in the pre-0.85 format, which
   carried no sender identity, are refused.
2. **The installation allows it.** `[KiTTY] sendcmdmode=yes` in kitty.ini —
   **off by default**, so nothing arrives anywhere until you turn it on.
3. **The broadcast key matches.** Each installation derives its own key, so a
   portable copy on a stick and an installed one cannot type into each other by
   accident. Set your own with `[KiTTY] sendcmdgroup=<text>`, or per session.
4. **The session accepts broadcasts.** Off per session, ticked in
   **Session > Broadcast**, or from the terminal's **Tools > Accept broadcast**
   for the current window.

**Session > Broadcast** also shows the key this session listens for, with
**Copy** (it is long, and its whole purpose is to be carried to another session)
and **Clear** (back to the installation's own). A line under the field shows where
the key came from: generated for this installation, taken from kitty.ini, or set
for this session.

**Aiming a broadcast.** `-sendcmdkey <key>` sends to the sessions carrying that
key instead of the installation's. Give a group of sessions the same key and one
command reaches exactly those, and nothing else:

    kitty.exe -sendcmdkey lab-row-3 -sendcmd "systemctl restart nginx"

**Several commands at once.** `-sendcmdfile <file>` sends every line of a text
file as one command each, in order, with the auto-command pause between them
(an empty line is a bare Return); `-sendcmdkey` applies to it too.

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
installation** as an editable field (empty = derived from where this copy is
installed; type one to join or split installations, **Clear** derives again),
and a **send console** - the saved sessions that accept broadcasts, or the open
terminals that accept right now, grouped by key; pick the groups, type or load
the commands (one per line), press **Send Commands**. Only the open-terminals
view can send. Send goes to the groups selected under **Send to these
groups:**. The sessions list above them is a view only: no row there can be
selected. After a send the same
groups stay selected, so the next command goes to them again. A window closed
in the meantime drops out. **Session > Broadcast** carries an **open global Settings**
button that jumps there.

**You can see it in the title.** A terminal that actually receives broadcasts
(session ticked *and* master switch on) shows `(BROADCAST)` in its window title,
next to the other markers.

⚠️ **None of this is a security boundary.** Anything running under your account
can read the key and post the same message. The gates exist to stop accidents —
the line meant for three lab boxes landing in the production session left open
behind them — and to keep the feature off until you ask for it.

**How to enable:** tick **Enable "Accept broadcast" on application level** on
**KiTTY++ Settings > Automation > Broadcast** (`[KiTTY] sendcmdmode=yes` in
kitty.ini), then tick **Accept broadcast messages for this session** in
**Session > Broadcast** (or **Tools > Accept broadcast** in a running window).
Send with `kitty.exe -sendcmd "<text>"`, `kitty.exe -sendcmdkey <key> -sendcmd
"<text>"`, `kitty.exe -sendcmdfile <file>`, `/command <text>`, or the send
console on the Broadcast leaf.

(no screenshot)

### Protection against keyboard input

KiTTY++ lets you shield a session against accidental or unintended keystrokes. When you turn on **Protect**, the terminal window ignores all keyboard input, so a stray key press can't disturb a running command or important output. You can also toggle this mode with the **CTRL+F9** key combination, and the window title changes while protection is active so you can tell at a glance that the session is locked.

**How to enable:** System menu **Protect** — locks the keyboard so accidental keystrokes can't reach the session.

<img src="docs/features/img/ex_protected.png" width="607" height="156" alt="A protected terminal: (PROTECTED) in its title">

### Word navigation modifier

In a terminal, jumping the cursor a whole word left/right is driven by an xterm
escape sequence that the remote shell binds to *backward-word* / *forward-word*.
PuTTY emits it on **Alt + ←/→**. KiTTY++ adds a setting to choose which modifier
sends it — **Alt** (the default, unchanged), **Ctrl**, or **Both** — so you can do
word navigation with **Ctrl + ←/→** if that matches your shell bindings or muscle
memory.

**How to enable:** Configuration box → **Terminal → Keyboard → "Word navigation
(Left/Right arrows)"**, pick Alt / Ctrl / Both.

This option only takes effect when **Shift/Ctrl/Alt with the arrow keys** is set to
**xterm-style bitmap** — KiTTY++'s default. In the *"Ctrl toggles application mode"*
setting the arrow-key modifiers aren't encoded, so no word-navigation remapping is
possible.

(no screenshot)

### AltGr sends Alt

On an international keyboard layout, **AltGr** is how you type the characters printed on the front of the keys — on a German layout `AltGr+Q` gives `@`, `AltGr+E` gives `€`. Windows produces those by treating AltGr as Ctrl+Alt, which is also how a terminal application sees a plain `Alt+key`. Programs inside the terminal therefore cannot distinguish "I typed a euro sign" from "I pressed Alt+E".

KiTTY++ lets you choose which of the two you get:

- **Off (the default):** AltGr composes characters, as the layout intends. `AltGr+Q` sends `@`.
- **On:** `AltGr+key` is delivered as `Alt+key`, so an application that binds Alt shortcuts — Midnight Commander, Emacs, a TUI with an Alt-driven menu — sees them.

Turn it on only if you need those shortcuts and do not need the layout's extra characters in the same session; the two cannot both work, which is why this is a switch and not a mode KiTTY++ can guess.

This is **not** the same as *"AltGr acts as Compose key"* on the same panel. That is PuTTY's own Compose feature, where AltGr followed by two more keystrokes builds one character (Compose, `a`, `'` → `á`); it does not change what a single AltGr keypress sends.

**How to enable:** **Terminal > Keyboard**, *"AltGr sends Alt"*.

(no screenshot)

### Quick start of a duplicate session

KiTTY++ lets you instantly open a second window that inherits all of the current session's settings, so you can run another connection to the same host without reopening the launcher or re-entering details. For an even faster shortcut, hold **CTRL + SHIFT** and left-click anywhere in the window to launch the duplicate (needs the mouse chords setting, `mouseshortcuts` in `[KiTTY]`, on by default).

**How to enable:** the duplicate itself needs nothing - it is the **Duplicate Session** entry of the terminal window's menu (right-click the title bar, or Ctrl+right-click inside the window). The Ctrl+Shift click needs the mouse chords: Application > KiTTY++ Settings > Keys & Mouse > **Mouse chords (duplicate session, send to tray)**, on by default (`mouseshortcuts=yes` in `[KiTTY]`).

**Inherit New Session...** is the same idea with a stop: the new window comes up at the **configuration box** carrying those settings, so something can be changed before connecting. Otherwise the box opens without a host, ready for a fresh one.

A login you typed at the SSH prompts counts as part of those settings. Once the server has accepted it, the user name and password go into the running session, so the duplicate logs in without a prompt — and WinSCP, FileZilla and kscp are started with the same login, not only with one that was stored in the session. A password the server refused is discarded, and so is the answer to a one-time code or any other challenge put on top of the password. Nothing reaches the settings store unless you save the session yourself, and **Application > Security > Interactive Login** (`userpasssshnosave=yes` in `kitty.ini`) switches the whole thing off.

**Save as New Session...** in the system menu keeps a window's connection as a saved session - one opened from an `ssh://` link, Quick Connect or a typed host, with its user name and the password it logged in with. It opens **Change Settings** on the Session panel with the host in the name field (`user@host` when a session of the host's name exists); **Save** there writes the session, and requires a confirmation first when the name exists already. A window that had no saved session belongs to the new one from then on: a later `/save` writes there, and Windows reopens it after a restart. A window that has a saved session keeps it - for it, Save under another name is a copy. `/savenew <name>` in the command box saves and always switches the window.

**After the first login to a new host** - a window with no saved session whose host key was accepted for the first time, with Accept or a typed yes (not Connect Once) - a notice offers to keep the connection: **Save Session** opens the same Change Settings, **Not Now** (or letting it run out, 15 s by default) leaves it, **Don't ask again** switches the offer off (`offernewsessioncreation=no`; back on with *Application → KiTTY++ Settings → System → Session Integration*). The host's key is stored by then, so the offer does not come back for that host.

#### Working through a cluster, one key at a time

Put the two together and a room full of near-identical machines takes one keystroke each.

1. Work in **quick connect**. Either start from **Default Settings** once — which arms it until you load some other session — or set `loadlastsession=no` under `[ConfigBox]` in `kitty.ini` to work that way always.
2. Bind Inherit New Session to a key, e.g. `opennewcurrent={CONTROL}N` under `[Shortcuts]`.

Now, from any connected window, **CTRL+N** opens a configuration box with everything from that session — user, port, keys, appearance, the lot — and the **host name already in it and selected**. Type over it for an unrelated machine, or edit the one character that differs (`web01` → `web02`), press **Enter**, and you are connected. Repeat from the new window and you walk the whole cluster without touching the launcher or retyping a single setting.

(Binding CTRL+N does take `^N` away from the shell in that window; pick another key if you need it.)

(no screenshot)

### Window title placeholders

KiTTY++ can expand dynamic placeholders in the **Window Title** setting so the title reflects the active connection.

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

For full details and examples, see [`docs/window-title-placeholders.md`](docs/window-title-placeholders.md). If a remote shell later replaces the title, enable **Terminal → Features → Disable remote-controlled window title changing** (`NoRemoteWinTitle=1`) to keep the placeholder-expanded title.

(no screenshot)

### Host-Title and Window-Title together

**Combine Host-Title and Window-Title** on **Window > Title & Icon** shows the title the remote host sets beside the session's Window-Title, joined by ` | `: *Configured first* or *Host first*. Host first puts the Window-Title at the end, where the taskbar cuts long titles off. Until the host sets a title, the Window-Title stands alone. With remote title changing disabled there is no Host-Title to combine. **Icon-Title** on the same panel sets the taskbar text of a minimised window and its label in the launcher. Empty, the Window-Title is used.

(no screenshot)

### Serial lines: speed, port, Find speed

On a serial session the terminal window's menu has a **Serial** submenu:

- **The speeds** 300 to 2000000 baud, the one in force ticked. A speed applies to the open port at once. A speed the port refuses is reported in the Terminal Window's Event Log and in the terminal. The previous one stays in force (the same for Change Settings).
- **Find speed** listens at each speed of the list for a second and sends nothing. It scores what arrives: the share of printable characters, less the framing and parity errors the port reports. The best speed is set, or the old one stays. It ends with one line in the terminal and in the Event Log: `Find speed: 115200 baud chosen.`, `Find speed: no data received, speed stays at 9600 baud.` or `Find speed: no speed gave readable data, speed stays at 9600 baud.` The data received during the scan is not shown. A device that sends nothing (it waits for input) cannot be detected this way.
- **The ports** detected now (`COM5 - USB-SERIAL CH340`), the one in use ticked. A port restarts the session on it. Closing a port drops DTR, which resets many boards (an Arduino among them).

**Connection > Serial**: *Serial line to connect to* and *Speed (baud)* are editable drop-downs. The line list holds the ports detected when it opens, so a port not plugged in yet can still be typed (`COM12`, `\\.\CNCA0`). The Session panel shows the same two drop-downs in place of *Host Name* and *Port* while *Serial* is selected.

**Quick Connect Serial**: the configuration box on Serial with the first port detected and the speed of the last quick serial connect (`[ConfigBox] quickserialspeed`, 9600 before the first). `kitty.exe -quickconnectserial`, the launcher's tray menu (**Application > KiTTY++ Settings > Launcher > Quick Connect Serial in the tray menu**, `[Launcher] trayquickserial=yes`) and the tray double-click (*Quick Connect Serial*). A quick connect switched to Serial fills in the same two values.

(no screenshot)

## Graphical features

### An icon for each session

KiTTY++ lets you assign a distinct window icon to each saved session, so you can tell your terminals apart at a glance in the taskbar and on screen. You can pick from 52 built-in icons (symbols for servers, databases, clouds and more on coloured tiles, computers in seven colours, the digits 0-9) or point to your own .ico file or icon library.

**How to enable:** Configuration > **Window > Title & Icon**: choose a per-session icon (from the embedded icon set or a .ico file).

<img src="docs/features/img/config_icon.jpg" width="585" height="497" alt="An icon for each session">

### Send to tray

When you run long background batches or just keep KiTTY++ open to maintain SSH tunnels, you can tuck the window away into the Windows system tray (the notification area in the bottom-right corner of the screen) so it stays out of your way. You can send an open session to the tray on demand, have a session start there automatically, or launch one straight into the tray from the command line. Clicking the tray icon brings the window back when you need it.

**How to enable:** **Window > Send to tray** in the terminal window's menu (right-click the title bar, or Ctrl+right-click inside the window) for a window that is already open. To have a session start there, tick **Send to tray on startup** in Configuration > **Window > Behaviour**; on the command line, `-send-to-tray` does the same for one launch. A session starting in the tray stays visible until it is actually connected, so host-key and password prompts are never hidden behind the tray icon. With the option on, minimising the window also sends it to the tray. Click the tray icon to restore it.

A **right click or a Ctrl+click on the window's minimize button** sends it to the tray too, like the menu entry. So do **Ctrl+F6** and a **Ctrl+middle-click anywhere in the window**; the latter needs the mouse chords: Application > KiTTY++ Settings > Keys & Mouse > **Mouse chords (duplicate session, send to tray)**, on by default.

With many windows, one tray icon each gets crowded, so where a window goes is a setting: **Application > KiTTY++ Settings > Terminal**, **Terminal minimize to Tray/Launcher** (`[KiTTY] traymode`):

- **Launcher if running, else Tray (default)** (`auto`) - while the [session launcher](#session-launcher) runs, the window is hidden into it; otherwise it gets its own tray icon. Nothing changes for a user who never starts the launcher.
- **Tray icon per window** (`own`) - one icon per window in the notification area, as before.
- **Launcher (starts one if needed)** (`launcher`) - the window is hidden the way the launcher's **Hide** hides it: no taskbar button and no icon of its own. It is listed in the launcher's **Open Sessions**, and choosing it there brings it back. With no launcher running, one is started first (the same `kitty.exe -launcher`); if none comes up, the window gets its own tray icon after all.

A window hidden into the launcher shows itself again if that launcher is killed or crashes, after the delay set by `[Launcher] unhideafter`, like every window the launcher hid.

<img src="docs/features/img/config_sendtotray.jpg" width="585" height="497" alt="Send to tray">

### One confirmation for many windows

When several KiTTY++ windows are closed together - the taskbar's **Close all windows** - one exit confirmation covers all of them: **Are you sure you want to close these 12 sessions?** Yes closes them all, No keeps them all. Windows closed within about a second of the first one count as closed together; a window alone keeps its usual confirmation, and a window closed while the shared one is up gets its own. Windows with **Warn before closing window** off close at once and are not counted.

### Ctrl+Tab between windows

**Ctrl+Tab** brings the next KiTTY++ window to the front, in the order the windows were opened; **Ctrl+Shift+Tab** goes the other way. It switches only between windows that have **Switch Terminal Windows using Ctrl+TAB** on.

**How to enable:** two switches, both needed. Per session: Configuration > **Window > Behaviour**, **Switch Terminal Windows using Ctrl+TAB** (off by default). For the installation: **Application > KiTTY++ Settings > Terminal**, **Ctrl+Tab window switching (needs per Session Setting too)** (`[KiTTY] ctrltab`). `-noctrltab` turns it off for one window.

### Transparency

KiTTY++ lets you make a terminal window see-through, so you can watch what's happening behind it while you work. You set how transparent the window is, and you can fine-tune the level on the fly using the numeric keypad: **CTRL +** (or **CTRL+UP**) makes the window more opaque, while **CTRL -** (or **CTRL+DOWN**) makes it more transparent. The setting can be defined separately for each session. Note that transparency may interfere with certain window-management or screen-capture tools, so leave it off if you rely on those.

**How to enable:** Configuration > **Window > Appearance > Background** (set the level), and the system-menu **Transparency +/-** items to adjust it live. `0` is fully opaque and is the default for a new session; `255` is as see-through as it goes. Set a session to `-1` to lock it opaque — the menu entries are then not offered and the keyboard shortcuts decline, which is what you want when an accidental **CTRL+DOWN** must never dim that window. `transparency=no` in the kitty.ini `[KiTTY]` section removes the feature altogether, for every session. With Direct2D, a window that may be transparent is layered from its creation; one opened opaque stays opaque, and a transparency change applies to the next window. `/transparency` acts on the terminal window.

<img src="docs/features/img/config_transparency.jpg" width="585" height="497" alt="Transparency">

### Roll-up

Roll-up makes the window collapse "into" its title bar, hiding the terminal area so only the title bar remains visible. It's a handy way to save screen space and keep your desktop tidy when you have several windows open, and you can expand the window again whenever you need it. Besides the menu item, you can also roll up by pressing CTRL+F12, or by holding CTRL and clicking the title bar with the left mouse button.

**How to enable:** System menu **Roll-up** — shades the window down to just its title bar (click again to restore).

(no screenshot)

### Always on top

Always on top (formerly "Always visible") keeps a KiTTY++ window in the foreground, on top of all your other windows, so you can keep an eye on it while you work elsewhere. This is handy for monitoring a session, a log, or a long-running command without it slipping behind other applications. You can toggle it from the system menu, or with the **CTRL+F7** keyboard shortcut. While active, the window title carries an **(ONTOP)** marker.

**How to enable:** System menu **Window > Always On Top**.

(no screenshot)

### Font management

KiTTY++ puts font and colour controls into the terminal's menu, under **Window**: **Font Up** and **Font Down** change the font size on the fly, **Font Reset** returns to the size the window had before the first change, **Invert colours** swaps the text and background colours, and **Black on white** switches to a light screen. Font size can also be changed quickly by holding **CTRL** and scrolling the mouse wheel.

**How to enable:** terminal menu > **Window** > **Font Up / Font Down / Font Reset** to resize the terminal font on the fly.

<img src="docs/features/img/ex_fonts.png" width="704" height="639" alt="Font Up / Font Down / Font Reset, Invert colours, Black on white in the terminal menu">

### Line spacing

Terminal fonts pack their lines tightly. **Line spacing** stretches each row to a percentage of the font's own line height, so text is easier to read without changing the font size. 100 % leaves the font's metrics untouched; above that, the extra height is shared evenly above and below the text.

Past 100 %, line-drawing characters no longer join up between rows — the gap between cells is real, and the terminal cannot draw across it. That is why the default is 100 %.

**How to enable:** Configuration > **Window > Appearance** > **Line spacing (100-300 %)**.

### Search the scrollback

**Ctrl+Shift+F** (or **Find...** in the window menu: right-click the title bar, or Ctrl+right-click inside the window) opens a small find bar at the top right of the window. Type, and every hit in the scrollback and on the screen turns amber, with a tick beside the scrollbar where the failed-command marks are; the counter shows how many there are ("12 of 340").

- **Up** (the default button, also **Enter**, **F3** and the up arrow in the field) goes to the next hit towards older output; **Down** (**Shift+Enter**, **Shift+F3**, the down arrow) towards newer. The current hit is brighter and is brought into view. **Ctrl+Enter** or **Ctrl+F3** goes to the first hit (the oldest output), **Ctrl+Shift+Enter** or **Ctrl+Shift+F3** to the last one; these keys work only in the find bar. While there are hits, the bar slides open a second line that shows Enter and Shift+Enter (older and newer hit) and the Ctrl keys, and closes it again when nothing is found.
- The case counts while the **Case sensitive** box right of the counter (**Alt+C**) is ticked. A capital letter typed ticks it ("smart case"): `error` finds `Error` and `ERROR`, `Error` finds only `Error`. Taking the last capital out unticks it unless you ticked it yourself. Unticked by hand, `Error` finds `error` too. Ticked by hand, `error` finds only `error`. The box keeps its setting while the window stays open. A hit may run across a line that wrapped. When nothing is found the field turns red.
- The rows in view are searched first, so their hits show at once; the counter reads "searching..." until the whole scrollback is done.
- Drag the bar by its grip (⋮), the counter or its edge to put it elsewhere in the window. A stored session keeps that place (`SearchBarPos`), counted from the top right corner, so the bar stays put when the window is resized. While the program status panel (OSC 7501) is shown at the top right, the bar opens below it.
- While the bar is open the view stays where it is, also while output keeps arriving; new output is searched too.
- **Esc** or the close button closes the bar. The view stays, the current hit keeps its highlight until the next key or new output; nothing is selected, so the clipboard keeps what it had. Opened again in the same window, the bar shows the last text, selected so typing replaces it, and the hit it was closed on is current again - unless the window was resized or a full-screen program ran in between, then only the text.
- While a full-screen program runs (vim, less, htop - the alternate screen has no scrollback) the bar reports that it is not available; such programs have their own search.

**How to enable:** nothing to switch on. The key is `search` in `[Shortcuts]` (Application > KiTTY++ Settings > Keys & Mouse > Shortcuts); Ctrl+Shift+F takes precedence over a sixth User Command, whose Ctrl+Shift+F would otherwise fire.

### Lines re-wrap when the width changes

When the window gets narrower or wider, lines that wrapped are joined and cut again at the new width, in the scrollback and on the screen, as in Windows Terminal: a long line that wrapped in a narrow window becomes one row again when the window grows.

- A line the program ended stays a line of its own; the cursor stays on the same character, so the shell goes on writing in the right place.
- Pictures (kitty graphics, Sixel, iTerm2) move with their line; search hits and the failed-command marks follow their text.
- Rows a shorter window pushed into the scrollback still come back when it grows, also after a width change.
- With a long scrollback the newest rows and the rows in view are re-wrapped at once, the rest within a second or two after.
- While the window frame is dragged, the lines re-wrap each time the frame rests a moment, and the server receives the new size then; the older scrollback follows when the drag ends.
- Left alone: full-screen programs (vim, less, mc), which redraw themselves; double-width rows; the local prompts before the session starts.
- While the shell sits at its prompt and sends the prompt marks (OSC 133, shell integration), the prompt line stays as the shell drew it and the shell draws it again at the new width. Without the marks, a shell that redraws its prompt on a resize (bash, zsh, fish) can leave a doubled prompt row, as in Windows Terminal.

**How to enable:** on by default. **Window > Re-wrap lines when the width changes** (`RewrapOnResize`); off, each row keeps the width it was written at, as in PuTTY.

### Scroll position across a resize

Resizing the window keeps the scroll position: a view scrolled up into the scrollback goes on showing the same lines after the window grows or shrinks, and only a view that was at the bottom follows the bottom. A window made shorter than the rows below its cursor keeps those rows while the main screen is in front: the next growth gives them back before any blank row is added. Any output, a reset, a cleared scrollback, a width change or the alternate screen drops the kept rows, so old text never comes back over a screen that may have changed. New output still resets the view only when **Window > Reset scrollback on display activity** is on; output arriving within a second after a resize, the remote side redrawing for the new size, does not reset the view either.

### A fixed window position

A session can open its window at a position you choose, instead of wherever Windows puts it. It is the companion to *Remember window position and size* — that one follows the window around as you move it, this one pins it.

Both can be set, and then the fixed position wins: an explicit instruction beats a convenience. That order matters if you use both, because a remembered position silently stops having any effect once a fixed one is set.

**A position that no longer exists cannot strand a window.** Monitors get unplugged and resolutions change, and a position saved against a screen that is no longer there would otherwise open the window somewhere you cannot reach it. KiTTY++ checks the pinned spot against the monitors you have now and moves the window onto the nearest one if it does not fit on any of them.

**How to enable:** **Window > Appearance > Position**; the remembering variant, *Remember window position and size*, is on the same panel.

(no screenshot)

### The window position, per session and per monitor layout

*Remember window position and size* re-opens a session's window where you last left it, at the terminal size it had. When the window closes, its top-left and its size in columns x rows are saved for **this session** and for **the arrangement of monitors it was on**; opening the session again on that layout puts the window back there, at that size. Docking a laptop or unplugging a screen therefore never drags a window onto a monitor that is no longer there - each layout keeps its own entry - and because the size is kept as a terminal grid rather than in pixels, a layout with another DPI gets the same columns and rows at the pixel size they need there. A maximised window (also one minimised from maximised) is remembered with its normal place and opens maximised again; un-maximising returns the window to its place. A window closed while minimised from its normal size is not remembered.

**Never out of reach.** An entry whose top-left is on no current monitor is moved onto the nearest monitor's work area, and a grid larger than that work area is reduced to fit.

**The panel shows what the window will do.** With the checkbox on, *Top* and *Left* on the Position panel and *Columns* and *Rows* on the Window panel show the session's entry for the monitor layout the configuration window is on now, and *Save* writes what you typed back into it.

**Sessions without a session.** An unnamed session - a host typed in and opened without saving - and a window opened as *Default Settings* have nowhere of their own to keep an entry. They share one position per monitor layout, written when such a window closes and gated by the checkbox as it stands in Default Settings; a named session that has no entry for the current layout yet opens at that shared position once, until its own window has closed there. *Default Settings* itself is never changed by a closing window. **KiTTY++ Settings > Appearance > Shared window position** shows the shared entry for the current layout and how many layouts hold one, and *Reset* removes them all - sessions keep their own entries, and the configuration window's own position is not touched.

*Save settings on exit* (Window > Behaviour) is unchanged: it saves everything the session holds, position and size included, so with it on a fixed position moves along with the window.

**How to enable:** **Window > Appearance > Position**, *Remember window position and size* - on by default. Stored in the session as `TermPos_<layout>`, one value per monitor layout; deleting a session removes them with it, and a session saved under a new name takes the loaded session's entries along, so the copy opens where its original does. Session Lockdown (Session > Comment & Lock) does not stop it: a locked session still stores its window position.

(no screenshot)

### Background image

KiTTY++ can display a picture behind your terminal text, giving each session window a custom backdrop. It supports BMP, JPEG and PNG images - JPEG and PNG through Windows' own imaging component, which XP has only with the Microsoft .NET Framework 3.0 (or the WIC redistributable) installed; BMP works everywhere - and you can adjust how strongly the image shows through with an opacity setting or rotate through several pictures as a slideshow. This feature grows out of the covidimus patch integrated into KiTTY++.

**How to enable:** Add `bgimage=yes` to `[KiTTY]` in kitty.ini (the key is `bgimage`, not `backgroundimage`), then configure **Window > Appearance > Background** (image file, opacity, slideshow). The mark strip beside the scroll bar (search hits, failed-command marks) shows the image under its ticks, as text cells of the default background do.

<img src="docs/features/img/ex_background.png" width="607" height="246" alt="A terminal over a background image">

### Terminal renderer (Direct2D)

The terminal window is painted with Direct2D and DirectWrite, which draw on the graphics card, or on request with GDI, as every Windows program was. The GPU path makes a full repaint of a large window several times cheaper, so paging through output in a maximised window keeps up with the display, and it brings DirectWrite's text rendering. `renderer=gdi` in the `[KiTTY]` section of kitty.ini switches to GDI, which every Windows has. Direct2D needs Windows 8.1 or newer. Where it cannot be used the window silently uses GDI. A window that is on Direct2D shows it: a small "D2D" pill in its top-right corner for the first three seconds, then it fades. Text looks slightly different between the two renderers (glyph placement, ClearType). A font family that puts more than four weights under one legacy name (Thin to ExtraBold all as "Jetendard") can draw thinner under Direct2D, which then matches another face of the family than GDI: "Direct2D: use GDI font selection" (`d2dgdifont=yes`) makes Direct2D draw with the face GDI selects. A character the chosen font lacks is borrowed from a fallback font on both paths: an `[FontFallback]` `override=` range first, then the `fallback=` list (your fonts, then a fixed built-in list), on both renderers. Past that they differ: GDI shows the font's box when neither has the character, while Direct2D goes on to Windows' own DirectWrite fallback, which picks from every installed font, so very few characters end as a box there. `active=no` turns off KiTTY++'s own choices on both paths - `override=` and the list - but not Windows' own font substitution outside them (GDI's font linking, Direct2D's DirectWrite fallback), which keeps drawing on both regardless, so a character it recognises can still show with the switch off. `override=` reaches plain Latin/ANSI text under Direct2D but not under GDI, which draws such text on a path that never consults it. Both renderers draw fallback glyphs in one colour, no colour emoji yet. Window transparency works with Direct2D too: a Direct2D window that may be transparent is layered from its creation; one opened opaque stays opaque, and a transparency change applies to the next window. A Direct2D window recovers from a graphics driver update or a GPU reset: it re-creates its drawing device at the next frame and repaints the whole window. After three failures in a row, each within five seconds of the last, it moves to Windows' software renderer (WARP) for good and writes one line to the Terminal Window's Event Log. Each drawing device the window makes writes one line there with the graphics adapter's name, vendor ID and device ID, marked "software rendering" for WARP or another software adapter.

On some systems the compositor keeps a Direct2D window's picture up and left of its place after the display woke or changed mode. The first column and the top row are cut. The windows behind show through strips at the right and the bottom. Seen on Windows 10 with Intel HD 530 graphics. Minimising and restoring the window puts it back. For such a system, **Application > KiTTY++ Settings > Terminal > Renderer**, group **Bugs**, **After a display mode or work area change (Direct2D)** (`[KiTTY] d2ddisplayrepair`) makes the window place its picture again right after each such change: **Move the window one pixel and back** (`move`), **Make the window one pixel wider and back** (`resize`) or **Hide and show the window** (`hide`, without Windows' animation). Move and wider skip a maximised window. Each repair writes a line to the Terminal Window's Event Log. **Do nothing** (`no`) is the default.

**Direct2D composition (new)** (`renderer=d2dcomp`) is a third choice for such a system: Direct2D draws as before, but the window is made without a redirection surface and its picture is shown by a composition visual of KiTTY++'s own, at the client area's place, instead of a swap chain that Windows places itself. Nothing else is drawn into the window, so it draws its own scroll bar: light or dark with the Appearance, the thumb dragged or the track clicked or held, the failed-command and search marks inside the bar instead of a strip beside it. The cursor blinks on a layer above the picture as with Direct2D. Transparency works as with Direct2D, title bar included. Where the composition cannot be made the window is made again for plain Direct2D, with a line in its Event Log. A window embedded in another program uses plain Direct2D.

**How to enable:** Direct2D is the default. **Application > KiTTY++ Settings > Terminal > Renderer** holds the renderer (GDI, Direct2D, Direct2D composition), **Direct2D: use GDI font selection**, the frame pacing and the repair above.

### Frame pacing

While output streams in, the window repaints on a pace instead of after a fixed pause. A Direct2D window (the default) lets the display set that pace: the swap chain signals the terminal when the compositor is ready for the next frame, so frames land one per refresh of whatever display the window is on, 60, 100 or 144 Hz, without the terminal guessing at timings. A GDI window has no such signal and paces on a timer instead. `framepace=auto` in the `[KiTTY]` section of kitty.ini, the default, means one frame per refresh, at 60 Hz as at 144, and every second refresh while Energy Saver is on, the one explicit request for less that Windows passes on to applications; plain battery is left to Windows, which already lowers what the hardware supports, the refresh rate included. With `auto` each frame is aimed at the middle of the refresh period Windows reports, so two frames never fall into one refresh; a frame that takes a third of the period and more to paint (a maximised GDI window) starts just after the refresh instead. A number instead of `auto` is a fixed cap in milliseconds that both renderers honour, and `framepace=0` restores PuTTY's fixed 20 ms cooldown. A minimised window paints at most once a second, and the moment it is restored Windows' own repaint shows the current screen. In every case the paint's own cost is counted in and painting never takes more than half the time, so a large window on a slow machine paces itself down instead of stalling.

What makes the timer side exact: every KiTTY++ timer runs on a high-resolution waitable timer where Windows has one (Windows 10 1803 and later), on a millisecond clock, instead of the 15.6 ms steps of the classic Windows timer that decided the frame rate before. Older Windows falls back to the classic timer and the old behaviour, so nothing changes for a machine that cannot do better.

What a given window gets, decided at start-up, never by a build:

| Renderer | Windows | What paces the frames |
|---|---|---|
| Direct2D | 8.1 and later | the compositor's ready signal: one frame per display refresh; a `framepace` number caps it |
| GDI | 10 version 1803 and later | the exact waitable timer at one refresh period as the desktop reports it (16 ms if it cannot); a `framepace` number replaces that |
| GDI | Vista to 10 before 1803 | a waitable timer on the 15.6 ms clock interrupt: the pace, rounded up to the next step |
| GDI | XP, and the 32-bit build there | the classic timer window, as PuTTY has always used |

Output also keeps reaching the screen while the window is being moved or a menu is open. Windows runs its own loop during those, and the terminal's own loop, where network data is digested and the window repainted, is parked until the mouse button is released, so `top` used to stand still while its window was dragged. A timer message that Windows' loop does deliver now pumps that work meanwhile.

### Synchronized output

A full-screen program (neovim, tmux, htop) that wraps its redraw in `CSI ? 2026 h` ... `CSI ? 2026 l` gets it on screen as one frame: nothing of the redraw is drawn until the reset, so a half-drawn screen never shows. The hold ends at the reset, after 200 ms at most by default (a program that never resets cannot freeze the window), when the window is resized, and on a terminal reset; a second `CSI ? 2026 h` during a hold does not extend it. `CSI ? 2026 $ p` (DECRQM) answers whether the mode is set, which is how programs detect it. The older DCS form works too: `ESC P = 1 s` starts the same hold and `ESC P = 2 s` ends it (iTerm2's form, which the other kitty terminal's terminfo entry lists, so tmux sends it under `TERM=xterm-kitty`), and mintty's `ESC P = 1 ; N s` holds for at most N ms. The limit is set per session under Terminal > Features, "Synchronized output (mode 2026) max hold, ms" (`SyncOutputHoldMs`, up to 5000): longer for full-screen programs redrawing over a slow link, `0` to turn the mode off, which DECRQM then reports as not recognised.

---

## Other features

### Automatic saving

KiTTY++ can keep a registry-mode backup of its settings, sessions, and host keys as **kittynew.sav** files. KiTTY++ writes a *fresh, timestamped* `kittynew-YYYYMMDD-HHMMSS.sav` — so the filename always reflects when that copy was written — and keeps the newest `[KiTTY] savbackupcount` of them (default 5). It is written when you open a session from the configuration dialog, when you apply **Change Settings** in a running session, when you add, edit or delete a named proxy, and — this is the case backups exist for — **immediately before you overwrite an existing session, delete a session, or delete a folder**. (Saving a session under a new name writes no backup: there is nothing yet to preserve.) Those three are taken *before* the change, so the newest backup still contains whatever you just overwrote or deleted; the others are taken afterwards and run in the background so they never hold up the dialog. Starting a session from the **Start** button does not write one. By default they live under `%APPDATA%\KiTTY` next to `kitty.ini`; advanced users can override the base path with `[KiTTY] sav=`. The name is `kittynew.sav`, not `kitty.sav`, so an older KiTTY installed side by side never has its backup overwritten. A copy set to PuTTY's hive (`[KiTTY] KiClassName=PuTTY`) backs up that hive into the same folder: a first start and `/loadreg` restore only a backup of the hive in use, and `savbackupcount` counts and prunes only those.

**Backup/restore:** each `kittynew-*.sav` is a Windows Registry export of KiTTY++'s configuration hive. To restore one, close KiTTY++/kageant/launcher first, then import the chosen file with Registry Editor or `reg import kittynew-YYYYMMDD-HHMMSS.sav`, and start KiTTY++ again. Backups are plain, unencrypted `.reg` files: the registry already holds saved passwords in protected form, so a second layer added nothing. Backups written by older versions with the retired configuration-password feature are still readable — KiTTY++ prompts for that password while loading one.

**What a restore brings back — and what it does not.** The file is written by Windows' own registry exporter, so every value returns with its original type and content: sessions, host keys, host CAs, named proxies, folders, window placement, kageant's startup keys, settings. The one thing that does not travel is **saved passwords on a different machine or user account**: in registry mode KiTTY++ protects them with Windows DPAPI, which is tied to the account that saved them. Restored on the same machine and account, everything comes back as it was; restored anywhere else, you get your sessions but their stored passwords have to be entered again. This applies to registry mode only — a **portable** store protects passwords with your master password, and is deliberately built so they can be unlocked on another machine, which is the whole point of carrying one around.

**Portable directory mode** (`kitty_portable.exe` / `savemode=dir`) is not affected by any of the above — it stores sessions as files and its backups are plain file copies. When settings are applied, KiTTY++ refreshes `Backups\kitty-portable-latest` and keeps timestamped backups such as `Backups\kitty-portable-YYYYMMDD-HHMMSS` under the portable config directory. By default it keeps 5 timestamped backups; set `[KiTTY] portablebackupcount=0` to disable or another number to change retention. The backup contains **everything in your portable configuration directory** — `kitty.ini`, `Sessions`, `Proxies` (named proxy definitions), `Security` (master-password salt/verifier), `SshHostKeys`, `SshHostCAs`, `Launcher` and the rest — so a restored backup keeps its sessions, proxies, launcher entries and master-password protection intact, and anything the store gains in future is included automatically. Only four things are left out: the programs themselves, the `Backups` folder, session logs (`*.log`) and any leftover diagnostic dumps (`*.dmp`) from versions before 0.84.1.65. To restore, close KiTTY++/kageant/launcher and copy the backup contents back into the portable config directory.

**How to enable:** Automatic in registry mode: on each of the events above, KiTTY++ exports its registry hive to a timestamped **kittynew-*.sav** (in `%APPDATA%\KiTTY`, or the `[KiTTY] sav=` path) as a safety backup, keeping the newest `savbackupcount`.

(no screenshot)

### Non-blocking connection errors

When a connection drops, is closed by the remote host, or the server reports a non-fatal error, KiTTY++ prints the message **inline in the terminal** rather than popping a modal dialog that blocks the window until you click **OK**. The window stays usable and closable, and the text remains in the scrollback so you can read or copy it. A **fatal** disconnect also badges the window title with a **⚠ (disconnected)** marker, so a minimised or background window shows at a glance that its session died; the marker clears automatically the next time the session connects. Host-key and weak-crypto confirmations still use a normal prompt. With **Reconnect automatically when the link drops** on (`[KiTTY] autoreconnect`, the default), a key pressed in a disconnected window restarts a session that had logged in. **Enter** also restarts one that never did, for example a window Windows brought back after a restart whose first login failed. Other keys typed into such a window do not redial a failed login.

**How to enable:** on by default. To restore the classic modal error boxes, set `[KiTTY] modalerrors=yes` in `kitty.ini`. With the boxes, a connection that cannot be opened shows its box and the window then stays open with the reason in it, so a failed Restart Session or reconnect does not close the window.

(no screenshot)

### Run the clipboard as a command

KiTTY++ can run the current Windows clipboard contents as a local command with the **Ctrl+F5** shortcut — handy for sending a prepared command line straight into execution. Because that runs whatever happens to be on the clipboard, KiTTY++ shows a **confirmation prompt** (displaying the command) before running it and a **tray notification** after launch, so nothing runs unexpectedly.

**How to enable:** the shortcut is built in; the two safeguards are on by default and toggled per session in **Window → Copy & Paste** ("Running the clipboard as a local command").

(no screenshot)

### Terminal environment (COLORTERM, TERM_PROGRAM)

Each new SSH or Telnet connection also sends `COLORTERM=truecolor` and `TERM_PROGRAM=KiTTY++`, so programs on the host can detect which terminal they run in and that it draws 24-bit colour: `TERM` (xterm, xterm-256color) carries no information about true colour, and tools such as the pi coding agent, editors and prompt themes read `COLORTERM` for it. `COLORTERM` is left out while the session's **Window > Appearance > Colours** has "Allow terminal to specify ANSI colours" or "Allow terminal to use 24-bit colours" unticked: the terminal would not draw what it promises. For the same reason the terminal type (**Connection > Login > Terminal details > Terminal-type string**) goes without a `-256color` ending - `xterm-256color` as `xterm` - while "Allow terminal to use xterm 256-colour mode" or ANSI colours is unticked; a name with a `.` goes as stored, and the stored setting never changes. A session's own value for either variable (**Connection > Login > Environment**) wins; an empty value there means that variable is not sent. An SSH server drops both silently unless its `sshd_config` has `AcceptEnv COLORTERM TERM_PROGRAM` (see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md)). A running session keeps what it sent.

**How to enable:** on by default. **Application > KiTTY++ Settings > Terminal**, **Send COLORTERM and TERM_PROGRAM to the server** (`[KiTTY] sendtermenv`) turns it off for every session.

(no screenshot)

### What the terminal reports

Programs query the terminal for what it can do, and every answer is built from what **this session** has switched on at that moment:

- **Device attributes** (`CSI c`, DA1): answered as a VT220, `ESC [ ? 62 ; ... c`, with only the attributes this session has - 1 (132 columns), 2 (a printer is set), 4 (Sixel), 22 (ANSI colour), 52 (the remote clipboard may be written). Not a higher class: a VT420 or VT510 answer would promise left/right margins and rectangular editing, which KiTTY++ does not have. An answer set with DECSCL 50 wins.
- **Terminal name** (`CSI > q`, XTVERSION): `KiTTY++` and its version.
- **Terminfo capabilities** (`DCS + q`, XTGETTCAP): `TN`, colours, true colour (`RGB`, `Tc`), the OSC 52 clipboard (`Ms`, only while it may be written), synchronized output (`Sync`), bracketed paste and focus reports - each in its own answer, as neovim reads them. Over SSH this gives a program more than `TERM` does.
- **Feature tags** (`OSC 1337 ; Capabilities`, iTerm2's form): true colour (both SGR forms), clipboard, mouse, cursor shapes, UTF-8, title, bracketed paste, focus, strikethrough, synchronized output, hyperlinks, notifications, Sixel, inline images, progress - each only while its switch is on. iTerm2's `OSC 1337 ; ReportCellSize` is answered with the cell in points and the scale (DPI / 96), as iTerm2's own tools query it instead of `CSI 16 t`.
- **Cursor shape and colours from programs**: `CSI Ps SP q` (DECSCUSR, Ps 1-6: blinking or steady block, underline, bar) overrides the session's cursor until `CSI 0 SP q` or a terminal reset - vim and neovim use it for a bar in insert mode. **Window > Appearance > Ease blinking** (`BlinkEase`) fades a blinking cursor and blinking text out and in. True colour is taken in both forms, `38;2;r;g;b` and the colon form `38:2::r:g:b` / `38:2:r:g:b` / `38:5:n` (and 48).
- **Underline styles and colours**: `4:0`..`4:5` (none, single, double, curly, dotted, dashed; `21` is double, as in xterm) and the underline colour `58:2::r:g:b` / `58:5:n` (also `58;2;r;g;b` / `58;5;n`; `59` = the text's colour again), as neovim sends them for diagnostics. Drawn alike by both renderers; XTGETTCAP answers `Smulx` and `Setulc`, so programs find them with any `TERM`.
- **Modes** (`CSI ? Ps $ p` and `CSI Ps $ p`, DECRQM): every mode KiTTY++ implements answers set or reset, "permanently reset" when a session setting turns the feature off, and "not recognised" for the rest.

**How to enable:** answered always. **Terminal → Features → Report as a VT220 with this session's features (CSI c)** (`ReportVT220`, on by default) - off, `CSI c` is answered `ESC [ ? 6 c` (a VT102) as before 0.85.1.14, and programs no longer find Sixel by themselves.

(no screenshot)

### The remote clipboard (OSC 52, OSC 5522, far2l)

A program on the remote host — `tmux`, `vim`, `nvim`, or anything that emits the standard **OSC 52** sequence — can put text straight onto your Windows clipboard, so yanking in a remote editor gives you something you can paste locally without selecting it with the mouse first. Only **text** travels this way; the sequence carries nothing else, so images and other clipboard formats are unaffected. A payload that arrives truncated or malformed is refused whole rather than pasted in part.

**Writes are set to Ask by default, and this is deliberately stricter than other terminals.** The answer lasts for the rest of the session, so a host that copies for you costs one dialog on its first copy and nothing afterwards.

<details>
<summary>Why Ask, and when to change it to Allow</summary>

**What the others do.** Ghostty permits OSC 52 writes unconditionally; Alacritty ships `OnlyCopy` — writes yes, reads no; kitty writes by default. On that evidence KiTTY++ first shipped **Allow** too, and there is a real argument for it: this direction cannot disclose anything to the host. Nothing of yours leaves the machine.

**Why we changed our mind.** Not leaking is not the same as harmless. A host that silently replaces your clipboard chooses what you paste *next* — and the next paste may go into a root shell, a config file, or a payment field. The classic form of this is a copied command that arrives with a trailing newline, so it does not merely land in your shell, it *runs* there. Nothing leaves the machine; something arrives on it, of the host's choosing, at a moment you think you are in control of.

**Why the question is affordable here, when it is not for reads.** The write question latches: one dialog per session, not one per copy. That matters, because a prompt people do not think is warranted is how a protection ends up switched off wholesale — kitty's own users describe its clipboard warnings as "so annoying that everyone will look for a fix and disable" them, and Ghostty has bug reports of read prompts firing repeatedly from nothing worse than Neovim polling the clipboard over SSH. A once-per-session question is not that.

**Set it to Allow if** you work mainly on hosts you administer yourself, and you copy from remote editors constantly enough that even one dialog per session is friction you would rather not have. What you give up: a compromised or hostile host — including one you trust that someone else does not — can put anything it likes on your clipboard at any time, and the first you would know of it is the title-bar marker and the frame tint. Those stay on either way, which is why Allow is a reasonable choice rather than a reckless one.

**Set it to Deny if** you never want a remote host touching the clipboard at all. Nothing else changes; local copy and paste are unaffected.
</details>

**Deny**, **Allow** or **Ask**, per session.

**Reads are the other direction, and are treated very differently.** Here the host requests *your* clipboard from KiTTY++ — the exfiltration risk for which upstream PuTTY omits OSC 52 altogether. A clipboard holds a password often enough to matter, and the host chooses the moment of the request, so reads default to **Deny**. **Ask** is the recommended setting: a read is then permitted only by answering the prompt, which shows how much text would be sent and the first few characters of it, and which offers to allow that one request, the next few minutes, a number of requests, or the rest of the session. **Deny** is the default button, the narrowest option is pre-selected, and no answer to the prompt is written to disk. **Allow** sends the clipboard without a prompt, for sessions whose programs you trust, such as a local WSL shell or your own hosts. The focus rule and the read limits still apply. But once the terminal window has the focus, a program in it reads whatever the clipboard holds, a password copied for another program included.

Three protections apply to every clipboard protocol at once:

- **Focus.** Nothing leaves the window while you are working somewhere else. An existing permission is *suspended*, not cancelled, and resumes without a new question when you return.
- **Limits.** How many reads a grant is worth, how close together they may come, how often you can be prompted, how large a payload may be (16 MB, enough for a 1080p image and far more than any text), and how often a server may overwrite your clipboard (10/second). A host that requests faster than the pacing limit has that request refused — it does not cost you the permission you gave.
- **Visibility.** The title bar shows a clipboard icon with an arrow — up when data left you, down when the host put something in — and on Windows 11 the frame is tinted, amber for a read and blue for a write. A standing permission appears at the end of the title in brackets. Tray notifications cover refusals and oversized payloads.

**KiTTY++ also speaks the kitty terminal's clipboard protocol, OSC 5522, in both directions.** Unlike OSC 52 it can identify the requesting program, so one you have approved gets no new question while that grant lasts, it reports real error codes instead of silence, and it carries content types: a write may put text, a PNG image or any other type on your clipboard in one transaction (text as ordinary clipboard text, a PNG as the "PNG" format image editors paste, other types under their own names), and a read may take text or an image back (a PNG as it is, a screenshot encoded to PNG). Reads and writes use the same permissions and the same limits as OSC 52 — one permission reachable two ways, not two settings — except that a 5522 write may be up to 64 MB, the least the specification allows. Base64 is validated strictly, as the specification requires. Paste events (private mode 5522) are supported: an application that sets the mode learns on every Paste what is on the clipboard and reads the type it wants with a one-time token, so an image pastes into a remote program. Two clocks bound two different things: each paste yields one token good for one read within ten seconds, and the dialog-free reads themselves last a configurable number of minutes after the application set the mode (30 by default), after which the mode stays set but every read meets the ordinary permission dialog. A read without a paste, a reused token or a stale one goes to that dialog too; the mode by itself hands over nothing. The title bar marks the mode with a diamond, filled while reads are dialog-free, hollow afterwards. The manual's "Paste events" section walks through a timeline.

**A remote `far2l` session shares the clipboard both ways** on its own protocol, under the same focus rule and the same size ceiling.

- **Reads follow a paste.** far2l gets the clipboard only within 5 seconds of a paste you sent from this window (Ctrl+V, Shift+Ins, a menu or mouse paste), and up to three more reads that follow it, as far2l's own terminal does. Any other read gets an empty clipboard, so a `cat` of a hostile file cannot take what you copied. Every served read is a line in the Terminal Window's Event Log and lights the clipboard marker. Refused reads are logged there too. There is no setting for this.
- **The question.** With **far2l shared clipboard** on Ask, a box on the terminal window puts up the question - "far2l wants to read/write the Windows clipboard." - with **Allow**, **Deny** (the default) and **Always allow this far2l**. The window keeps working while it is open. After the first box, another one comes only after a paste of yours, so a host cannot raise it again and again; a refusal stands until then. Allow lets far2l read only when you pasted just before the question. "Always allow" remembers that far2l's client ID in the session (`Far2lClientIds`), and it opens the clipboard without the question from then on; the paste rule still applies. **Forget always-allowed far2l clients** on the same panel empties the list.
- **Formats.** A far2l copy keeps all its formats together - text, its vertical-block mark and HTML (as the Windows HTML format). Large copies arrive in 16 KB parts, and far2l can check an unchanged clipboard by its data ID instead of reading it again.
- **Window.** far2l's Alt+F9 maximises and restores the window; it requests the largest size the window can have on its monitor. Focus reports (`ESC [ ? 1004 h`) are answered, so far2l knows when the window is in front - with **Terminal → Features → Disable focus reporting** unticked (the default for new sessions).

**How to enable:** **Window → Copy & Paste → Remote clipboard** for the three permissions and the focus rule; **→ Limits** for the numbers; **→ Notifications** for the title and tray markers.

**Colour queries.** OSC 10/11/12 colour queries (`ESC ] 11 ; ? BEL` and its siblings) are answered with the session's live colours, as `ESC ] 11 ; rgb:RRRR/GGGG/BBBB BEL`, the way xterm answers them; this is how vim and neovim learn whether the background is dark. OSC 4 palette queries are answered too. Setting colours over these sequences is not accepted.

(no screenshot)

### Notifications from the host (OSC 9, OSC 777, OSC 99)

A program on the host can show a notice near the clock, for example when a long build or a backup ends: `printf '\e]9;Build done\a'` (OSC 9, iTerm2), `printf '\e]777;notify;Backup;Finished\a'` (OSC 777, urxvt), or the kitty terminal's OSC 99 (as `kitten notify` sends it). The notice is KiTTY++'s own window, not a Windows toast: it is titled with the session's name (the host name for an unnamed session), so it always shows where it came from, and nothing of it is kept in the Action Center after it goes. The program's title is its first line, its text follows. A click brings the terminal window forward.

**Terminal → Notifications → Desktop notifications (OSC 9, 777, 99, 7501, 3008)**: Off, When not focused (the default), or Always (`HostNotify`). A program can request less (OSC 99 `o=unfocused`, `o=invisible`), never for more.

OSC 99 is supported in its core: ids, text sent in chunks and base64, `p=close` and `p=alive`, `p=?` (which answers with what is supported), urgency (`u=2` stays until clicked and is drawn in red, `u=0` goes after 5 seconds), the display time (`w`), and the click and close reports (`a=report`, `c=1`), which send the host only the notice's id. Icons, buttons and sounds are not. ConEmu's numbered OSC 9 commands are not shown as notices.

Limits: titles are cut at 256 bytes and texts at 2048. Control characters and invalid UTF-8 are removed. A window shows at most one notice every 2 seconds - a newer one replaces the one waiting. The Terminal Window's Event Log counts the ones dropped.

**Taskbar progress (OSC 9;4).** `ESC ] 9 ; 4 ; <state> ; <percent> BEL`, the form ConEmu and Windows Terminal use, shows progress on this window's taskbar button: 0 hides it, 1 normal, 2 error, 3 busy without a percentage, 4 paused. It is cleared when the session ends. **Terminal → Notifications → Progress and status on the taskbar button (OSC 9;4, 7501)**, on by default (`TaskbarProgress`). Windows 7 and later.

far2l's own notifications, sent over the far2l terminal extensions, show as the same notice, under the same setting and limits.

(no screenshot)

### Program status (OSC 7501) and prompt marks (OSC 133)

**See it for yourself:** copy [`docs/examples/kittypp-demo.sh`](docs/examples/kittypp-demo.sh) to your SSH server and run `bash kittypp-demo.sh` in a KiTTY++ window. It walks through the display and notification features one step at a time - underline styles, inline pictures and animation, the program status in the title bar, the notice and the overlay - and shows at each step what you should see.

A program on the host reports what it is doing: working (with a percentage or without), blocked (waiting for a permission, an answer or a login), done, failed or idle. Coding agents, build and deploy tools are the programs it was made for ([OSC 7501](https://www.superlogical.com/rex/docs/build/program-status)). A program can report several parts of its work at once, each under an id of its own.

The window's taskbar button shows the most urgent of them as a small icon: blocked (amber), failed (red), working (blue), done (green); done and failed go once the window has been in front. While working the bar shows the percentage, or runs busy without one; while blocked it turns yellow. A program that becomes blocked while the window is in the background makes the button flash. The title bar shows the same state as `(45%)`, `(working)`, `(blocked)`, `(failed)` or `(done)` (**Application > KiTTY++ Settings > Terminal > Show status information in the title bar**, on by default). Blocked, done and failed raise a notice near the clock, the program's name and the state on the first line, its message below and a **Go to the window** button (when the session's **Terminal → Notifications** allows it - When not focused by default; one notice every 2 seconds per window, for **Notices stay on screen, seconds**). While the title bar shows no status, the first such notice also offers **Show it in the title**, once per installation. Each of these changes is a line in the Terminal Window's Event Log too.

While two or more jobs report, a panel at the top right of the terminal lists them: a state icon, the job below its parent, the percentage or a busy bar, the program's message; a blocked job is highlighted, done ones are faded. It is about 90 % opaque, follows the light or dark theme, and never takes the keyboard. Drag it by its header to move it (the place is kept in the session); the x hides it until a new job starts (**Application > KiTTY++ Settings > Terminal > Show the program status overlay**, on by default, `psoverlay`).

Working and blocked end at the shell's next prompt, which the shell marks with OSC 133 when the shell integration is installed on the host, and when the session ends.

**The prompt marks in the scrollback.** With the shell integration, every prompt, every command's output and every failed command (an exit code other than 0) is marked on its line, and the marks move with the lines into the scrollback. **Alt+PgUp** and **Alt+PgDn** jump to the previous and next prompt, which then stands at the top of the window; **Alt+Shift+PgUp** and **Alt+Shift+PgDn** jump to the previous and next failed command; **Alt+End** selects, and so copies, a command's output: the command the last jump went to, the one at the top of the view when scrolled back, else the last one; **Alt+Home** selects the command line itself, without the prompt. Alt+Home needs the B mark (the start of the typed command): the optional line of the shell integration for bash, zsh and fish, or a program that sends it, such as pi. The keys are actions on Application > KiTTY++ Settings > Keys & Mouse > Shortcuts. In a window that has no marks, or under a full-screen program, they go to the host as before. A failed command's prompt line carries a thin red line along its top edge, and a strip of 4 px beside the scrollbar shows a red tick at each failed command's place in the scrollback, level with the scrollbar thumb when that line is the top line (**Terminal → Shell Integration → Mark failed commands (OSC 133)**, on by default, `FailedCommandMarks`; while it is on the window is 4 px wider for the same columns); `grep` without a match also exits 1 and is marked too. The only reply is the one to the feature query (`OSC 7501 ; ?`); nothing a program reports goes back. Reports over the specification's limits, and texts with control characters, are refused.

**How to enable:** **Terminal → Notifications**: **Progress and status on the taskbar button (OSC 9;4, 7501)** for the icon, the bar and the flashing, the droplist for when a notice is raised; **Application > KiTTY++ Settings > Terminal**, group **Title bar & Notifications**, for the title and how long a notice stays. On the host: a program that reports its status and the shell integration for the prompt marks - see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md), which also lists what every other OSC feature needs on the host.

(no screenshot)

### Contexts (OSC 3008)

The host reports which program has control and how programs nest - a shell, a command, `run0` taking root, a container, a virtual machine ([OSC 3008, UAPI.15](https://uapi-group.org/specifications/specs/osc_context/)). systemd 257 and later sends it from `run0`, `systemd-nspawn`, `systemd-vmspawn` and its shell profile script. KiTTY++ keeps the contexts a session has open, up to 32 deep; ordinary resets (`ESC c`) leave them alone, a new connection starts with none, and nothing is sent back. What a context states is the host's claim, shown as information, never a security check.

**Notice for failed commands:** a command whose context ends as failed or crashed raises a notice near the clock with its command line and its exit status or signal, under the session's **Terminal → Notifications** setting (When not focused by default). An interrupted command (Ctrl+C) raises none.

**Red frame while the host reports root:** the window's title bar and border turn dark red while the innermost context runs as root - `run0` without `-u`, a context whose target user is `root`, or a shell logged in as root - and return to normal when it ends or the connection does. A clipboard tint wins for its few seconds, workplace proxy mode's green wins over the red. Windows 11 only.

**Tinted background as root or as a switched user:** the quieter sign - the default background shifts slightly towards red in the same cases, and towards yellow while the context runs as another user through a switch (`run0 -u`), as run0 itself does; a login as another user is not tinted. Every Windows version. How far it goes is one setting for all sessions: **Application → KiTTY++ Settings → Appearance → Background tint**, Subtle (10%, the default), Medium (20%) or Strong (30%), `ctxtint` in kitty.ini; open windows follow a change at once. Cells with a colour of their own keep it; OSC 11 still reports the configured background.

**Context breadcrumb in the title bar:** one line at the right end of the title bar, left of the minimise, maximise and close buttons, shows where the shell is - `alice@web01 › root › nginx-test`. A segment stands for every place where the user or the machine changes - the login, `run0` to root or to another user, a container or VM by its name, an `ssh` onward - never for a single command. It shows only while something has switched (a plain login shows nothing), the root segment on dark red and a switched user on dark yellow. Clicks pass through it, so the title bar still drags the window there. A long chain shows the first segment, `…` and the last two. Without a title bar (full screen, title bar off) it goes to the top right of the terminal area. How opaque it is and where it goes, for all sessions: **Application → KiTTY++ Settings → Appearance → Context breadcrumb**, opacity 40-100% (70 by default, `ctxbreadcrumbopacity` in kitty.ini) and Place. **Terminal area, top right** (`ctxbreadcrumbplace=window`) puts it at the top right of the terminal area instead: dragged with the mouse (a stored session keeps that place, `ContextBreadcrumbPos`), the whole chain in its tooltip, hidden while a full-screen program uses the alternate screen (vim, less, htop). The program status panel (OSC 7501) then opens below it.

**A one-line notice** shows why the window turned red or yellow, and reports a program's switch to blocked, failed or finished (OSC 7501) or an OSC 9;4 progress error or pause. Seconds on **Application > KiTTY++ Settings > Appearance** (`osc3008ctxnotice`, `osc7501notice`; default 2, 0 = never).

**The Event Log badge** appears at the top right of the terminal when a notable line enters the Terminal Window's Event Log: something went differently than set, or a request of the far end was refused or limited. It reads "Event Log: 1 new" and counts up while it shows. Its tooltip holds the latest line. Routine lines (look-up, connection, key exchange, host key, login) never show it. A click opens the Event Log, which shows notable lines in bold behind an amber bar. While the Event Log is open, no badge. **Terminal Event Log badge:** on the same panel sets how long it stays: **Never**, **5 seconds** to **1 minute**, or **Until the Event Log is opened** (`eventlognotice`: `0`, a number of seconds up to 3600, default 5, or `open`). A bell sound file that does not play and an OSC 8 folder link without a program to open it are Event Log lines, not notices.

**How to enable:** **Terminal → Notifications → Notice for failed commands (OSC 3008)** (off by default) and **Context breadcrumb in the title bar (OSC 3008)** (on by default), **Terminal → Shell Integration → Red frame while the host reports root (OSC 3008)** and **Tinted background as root or as a switched user (OSC 3008)** (both on by default), `ContextFailNotice`, `ContextBreadcrumb`, `ContextRootFrame`, `ContextRootTint`. On the host: systemd 257 or later, see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md).

(no screenshot)

### far2l keys and mouse

A `far2l` started in a KiTTY++ window switches on the far2l terminal extensions, and from then on KiTTY++ sends it every key as a far2l key event instead of an escape sequence, as classic KiTTY did. far2l then gets what it gets on Windows: the press **and** the release of each key, left and right Ctrl and Alt apart, every Ctrl/Alt/Shift combination, the virtual key and scan code, NumLock, CapsLock and ScrollLock, the character the keyboard layout gives (AltGr characters and dead-key compositions included) and the repeat count. Ctrl+Shift+arrows, Ctrl+Alt+letters and the like reach far2l, which escape sequences cannot carry.

Mouse buttons, wheel and moves go to far2l as far2l mouse events, in cells, with the buttons held and the modifiers, where far2l requested the mouse. Shift with the mouse still selects text locally, Ctrl+right-click still opens the menu.

Only while far2l has the extensions on: when it exits (or the terminal is reset) keys go out as before. Event mode starts only once far2l has chosen its input features (its first request after switching the extensions on), so a stray switch-on string in host output - a `cat` of a file - leaves the keyboard as it is; and never while KiTTY++ itself prompts for a user name or password in the window. The events go only to the host. Meanwhile KiTTY++'s own keyboard shortcuts and Ctrl+Tab switching are off: Shift+F2…F12, Ctrl+F2…F12 and the rest go to far2l. Protect still holds: a protected window sends far2l nothing, and the Protect shortcut (Ctrl+F9) still unprotects it. Alt+F4 and Alt+Space go to far2l as well, not to the window. A key typed through an IME arrives at far2l as text.

While the key events are on, the window title ends in `[far2l keys]`. A notice near the clock, titled with the session name, reports when they turn on ("Keyboard: all keys go to far2l on the host. KiTTY++ shortcuts are off until far2l ends.") and off again ("Keyboard: far2l ended. KiTTY++ shortcuts are back."), whatever the host-notification setting; a state that lasts less than a second gets no notice.

**How to enable:** nothing to set; far2l requests it when it starts.

(no screenshot)

### Keys for programs that request them (kitty keyboard protocol, modifyOtherKeys)

A program that pushes kitty keyboard protocol flags (`CSI > flags u`) gets keys the way the protocol defines them: `CSI code ; modifiers u` with Shift, Alt, Ctrl, Super and the lock keys told apart, Escape and Ctrl+key unambiguous, repeat and release events, the shifted and base-layout key, every key as an escape code, the text a key types. Push, pop, set and query (`CSI ? u`) work, with one stack per screen, cleared by a reset. Neovim, Helix, fish and the pi coding agent request it.

A program that sends xterm's `CSI > 4 ; 2 m` (modifyOtherKeys) gets keys with modifiers as `CSI 27 ; mod ; key ~`: Shift+Enter, Alt+Enter, Ctrl+- and the like arrive as themselves instead of as Enter, Esc+Enter or nothing. Level 1 and the query `CSI ? 4 m` work too. When a program requests both, the kitty keyboard protocol is used.

KiTTY++'s own shortcuts and scroll keys keep priority. Without a request every key is sent as before.

**How to enable:** nothing to set, the program requests it.

(no screenshot)

### far2l images

far2l can show pictures in a KiTTY++ window - its image viewer, for one. They are placed over the text, cell-aligned and stretched to the cells far2l specifies or at their own size at a pixel offset, and far2l can move, rotate (90/180/270 degrees), mirror and delete them. They stay over the text until far2l removes them and do not scroll with it; a terminal reset, far2l's exit and the end of the session remove them too. Both renderers (GDI and Direct2D) draw them. far2l draws them with its ImageViewer plugin, opened from the plugins menu (F11) - F3 and the quick view (Ctrl+Q) show the file as text - which needs ImageMagick's `convert` on the far2l host.

Raw RGB and RGBA pictures always work; PNG and JPEG where Windows has the imaging component (Vista and later, and XP with the Microsoft .NET Framework 3.0 installed). A transparent part of a picture shows the terminal's background colour. Limits: one picture at most 4096 pixels a side and 8 megapixels, at most 64 pictures and 64 MB in all per window; a picture beyond a limit is refused and the refusal is reported to far2l.

**How to enable:** on by default; **Terminal → Image Protocols → Show far2l images**. Off reports to far2l that the terminal shows no images.

(no screenshot)

### Inline images (kitty graphics protocol)

A program on the host shows pictures in the window with the [kitty graphics protocol](https://sw.kovidgoyal.net/kitty/graphics-protocol/): the pi coding agent, `kitten icat` and several file managers do. A picture sits on the cells it was placed on and scrolls with the text into the scrollback; the alternate screen's pictures go when a full-screen program ends. Programs can place one picture several times, at a size in cells or pixels, crop it, and delete pictures by id, position, cell or column. Both renderers (GDI and Direct2D) draw them.

PNG and raw RGB/RGBA pictures are taken, sent in the data stream, also zlib-compressed and in chunks. Files, temporary files or shared memory on this PC that the host points to are never read. Unicode placeholders work: a virtual placement (`U=1`, `c` x `r` cells) shows where the text holds U+10EEEE with the image id as its foreground colour, the placement id as its underline colour and row and column as combining marks, so the picture is part of the text - it scrolls with it, survives tmux and screen and the redraws of full-screen programs, and goes when the text is overwritten; such a placement goes only with `d=i`, `I`, `r`, `R`, `n` or `N`. Animations play: frames (`a=f`, on a base frame or a background colour, edited, composed with `a=c`, deleted with `d=f`) with their gaps, played by the terminal (`a=a`, `s=3` looping, `s=2` waiting for more frames, `v` loops) or chosen by the program (`c`); a frame counts against the 128 MB, at most 1000 a picture, and a minimised window or one in the tray waits. A relative placement (`P`, `Q`, `H`, `V`) is anchored to another one, a number of cells from its top-left: it moves with that one, goes when that one goes, and never moves the cursor; chains are kept to 8 links. A picture is drawn over the text, or under it with a negative z-index: the text stays readable on top, and the picture covers coloured cell backgrounds too unless its z-index is below -1073741824, as the protocol defines. The block cursor stays over it. Limits: a picture at most 8192 pixels a side and 64 MB, a window at most 128 MB of pictures; a picture over a limit is refused with an error to the program. `CSI 16 t` (cell size in pixels) is answered, as programs query it to size their pictures.

A picture placed near the bottom of the window scrolls the screen so it shows whole, and the cursor ends right of the picture on its last row.

**How to enable:** on by default; **Terminal → Image Protocols → Show inline images (kitty graphics protocol)** (`KittyGraphics`). Off, the protocol is ignored as before and programs fall back to text.

(no screenshot)

### Inline images (iTerm2 OSC 1337)

iTerm2's picture sequence, `OSC 1337 File=`, as `imgcat`, `chafa -f iterm` and several file managers send it, also in parts (`MultipartFile=`, `FilePart=`, `FileEnd`). PNG, JPEG, GIF (an animated one plays, looping, with its frames' delays and disposal, as in iTerm2), TIFF (the first page) and BMP are taken, each decoded by the decoder Windows itself ships for that format; WebP and HEIF/AVIF through Microsoft's Web Media and HEIF Image Extensions where they are installed (Windows 11 usually has them; HEIC pictures also need the HEVC Video Extensions, AVIF the AV1 Video Extension). A codec another program installed is never used, and a format without its decoder is refused. Shown at their own size (narrowed to the window when wider) or at the `width` and `height` the program gives in cells, pixels or percent of the window, keeping the aspect ratio unless `preserveAspectRatio=0`. The pictures scroll and are drawn like the kitty graphics ones and share their limits, but they belong to their cells, as in iTerm2 and xterm: text written into a cell replaces that part of the picture, erasing removes it, and a new picture replaces the parts of older ones it covers (a video played frame by frame keeps one picture). kitty's delete commands by position remove them too. A download (`inline=0`) is never written to this PC, and no answer goes back to the program. WezTerm's `doNotMoveCursor=1` keeps the cursor where it was.

**How to enable:** on by default; **Terminal → Image Protocols → Show inline images (iTerm2 OSC 1337)** (`ItermImages`). Off, the sequence is ignored as before.

(no screenshot)

### Inline images (Sixel)

The DEC Sixel pictures that img2sixel, `chafa -f sixels`, timg, lsix, gnuplot and many other programs draw. A picture is decoded while it arrives, so a large one never sits in a buffer; it is placed at the cursor at its own pixel size, scrolls with the text, is drawn by both renderers and shares the limits of the other pictures. Like iTerm2 pictures (and unlike kitty's) it belongs to its cells: text written over it replaces that part, erasing removes it, and a new picture replaces the parts of older ones it covers, so a video drawn frame by frame (timg) keeps one picture. RGB and HLS colours, 256 colour registers (VT340 defaults; each picture its own unless mode 1070 is reset), repeats and raster attributes; with background select 1 the undrawn pixels are transparent. After a picture the cursor stays on its last row, in its first column, as in xterm - what chafa expects - until a program sets mintty's mode 7730 (timg does, before every picture); from then on the line below the picture, at its first column (7730 reset, as in mlterm, konsole and GNOME Terminal) or at the start of the line (7730 set); with mode 8452 set always right of the picture on its last row; a terminal reset returns to xterm's rule; with mintty's mode 7780 nothing scrolls - a picture is cut at the bottom and the cursor stays (also for iTerm2 pictures); DECSDM (mode 80) puts the picture at the top-left without moving the cursor. A picture placed near the bottom scrolls the screen. XTSMGRAPHICS (`CSI ? Pi ; Pa ; Pv S`) answers the number of colour registers (256) and the largest picture.

Programs find Sixel through the device-attributes answer, which lists `4` while this switch is on (see [What the terminal reports](#what-the-terminal-reports)).

**How to enable:** on by default; **Terminal → Image Protocols → Show inline images (Sixel)** (`SixelImages`). Off, Sixel is ignored as before and the old device-attributes answer stays.

(no screenshot)

### Paste size guard

Pasting into a terminal executes whatever the clipboard contains, line by line — so an accidental paste of the wrong (or huge) clipboard can flood the shell with unintended commands. KiTTY++ can require a confirmation before pasting more than a configurable number of characters, showing how large the clipboard is so you can abort a mis-aimed paste.

**How to enable:** on by default since 0.84.1.73-beta — a paste of more than 5120 characters requires a confirmation first, as Windows Terminal does. Its **Yes** button has the focus, so Enter pastes. The row lives on **Application > Security > Clipboard** as *"Warn before pasting more than [ ] characters"*; in `kitty.ini` it is `pastesize=<N>` in the `[KiTTY]` section. 0 never warns.

(no screenshot)

### In-app updater (Check for updates)

KiTTY++ can check whether a newer release is available and install it for you. *Check for updates* queries the official release list and, if a newer build exists, fetches the right asset for **how KiTTY++ was installed**: the per-user MSI, the system MSI (with an elevation prompt), or — for a **portable** copy — it just opens the download page. The downloaded installer runs only after it passes an **Authenticode check** (valid signature chain *and* the expected KAPPER publisher), is downloaded to a unique temporary `.msi` path, and is held locked against modification from verification through launch; anything that fails verification, fails to launch, or is cancelled is deleted and never run. A **stable** build will not silently install a **beta**: if the newest available build is a beta, KiTTY++ reports it and puts up a question first (proceed with caution). The launcher also surfaces update availability in its tray tooltip and menu.

**The tray programs report a new release while they run.** The launcher looks for an update at its start and again after every 24 hours, and announces a newer release once - balloon, tooltip line, menu entry. `kageant` holds the private keys and does no networking: shortly after its start and then once a day it reads the answer the terminal or the launcher stored, and shows a notice, a tooltip line and an **Update available** entry in its tray menu. That entry starts the `kitty.exe` beside it with **`-update`**, which opens the updater and exits; a `kitty.exe` the agent cannot verify requires a confirmation first. **Check for updates of KiTTY++** on Application > Updates (`[KiTTY] checkupdate`) is the one switch for all three; *Check for updates now* works with it off.

**How to enable:** system menu → **Check for updates**, or **`kitty.exe -update`** from a shortcut or script. Requires network access and honours your system/IE proxy settings; if the check can't complete it falls back to opening the releases page.

(no screenshot)

### kscp, WinSCP and FileZilla integration

KiTTY++ lets you transfer files without opening a separate program, reusing the host and credentials of your current session. The Tools menu (right-click the title bar) offers **Send File (kscp)** (Ctrl+F3), which uploads one file you pick into the running session, **Get File (kscp)...** (Ctrl+F4), which fetches a remote file into your download folder - a path on the clipboard is first checked on the server: a file found there gets a notice and the Save-As window, anything else opens a box that shows why and holds the path to correct or type; a URL, a text with control characters or an over-long name opens it at once, and `user@host:/path` of the session's own host and account is fetched by its path, **Start WinSCP** (Shift+F3), which opens a full WinSCP session on the same server, and **Start FileZilla** (Shift+F4), present only while FileZilla's executable exists. The menu shows each key; the keys are `sendfile`, `getfile`, `winscp` and `filezilla` in `[Shortcuts]`. An entry is greyed while the program behind it cannot be found. The **Terminal Windows Tools Menu** group on **Window > Behaviour** has a checkbox per entry (all on by default): unchecked, the entry is not shown for that session and its `[Shortcuts]` key does nothing. **Send File (kscp)** opens its file window in the session's upload folder (**Upload folder** on *Connection > File-Transfer-Settings*; empty = the global **Default Upload Folder** on *Transfers & Tools*, `uploaddir` in `[KiTTY]`; empty = your Documents folder). WinSCP receives the session password through its `/passwordsfromfiles` switch, never on the command line. WinSCP 6.0 and later read it from a named pipe that only the started WinSCP can open, once. No file is written. While a WinSCP is already running, the started one hands the session to it as a tab: the pipe then also opens for a process of the configured WinSCP.exe. An older WinSCP, or a Windows without the pipe client check, reads it from a temporary file with rights for your account alone and a random name. When neither a pipe nor a file can be made, the password is not handed over at all: WinSCP prompts for it. The Terminal Window's Event Log gives the reason. `kitty.exe -winscp` ends once WinSCP has read the passwords. KiTTY++ deletes it as soon as WinSCP has read it (its window is up), at the latest after a minute. A file a crashed KiTTY++ left behind goes at its next start.

**`~` over SFTP.** kscp and ksftp take a remote path that starts with `~` or `~user` as that home folder, as OpenSSH's scp and sftp do (`expand-path@openssh.com`, OpenSSH 8.7 and later). On a server without it, `~/x` is `x` in the login folder.

**Drag and drop.** Drop files or folders from Explorer onto the terminal window of an SSH session and kscp uploads them one after the other, a folder recursively (the default `-r` in *KSCP options*). They land in the first of these that applies: the OSC 7 tracked directory (tracking on, and the shell has announced one), the **Fixed remote upload directory**, else your home directory on the host. Every kscp transfer runs in a transfer window that shows kscp's output; on success a tray balloon reports the completion and the window closes, unless **Keep the transfer window open after success** on *Connection > SSH > KSCP* is on. A failure stays open regardless. The balloon - also after a ZModem receive or upload and after a kitten transfer in either direction - follows **System notification on finished up-/download** on *Transfers & Tools* (`transfernotification` in `[KiTTY]`, default on, no per-session form). **Upload Drag & Dropped Files on the Terminal Window** on *Connection > SSH > KSCP* (`KscpDragDrop`, on by default) is the switch: unchecked, the window is not registered for drops at all, so the mouse cursor refuses the file before it is let go. The *Tools* menu entries are not affected — they have their own switches on *Window > Behaviour*. **Type the remote path after a drop upload** on the same panel (`KscpDropTypePath`, off by default) types the remote paths of the dropped files at the cursor once they are uploaded: quoted for the shell, separated by spaces, without an Enter, as a paste (bracketed when the program requested it); a failed upload types nothing. A file in the home directory is typed as `~/name`, a dropped folder as the folder's path. **Shift** held while dropping does it for that drop with the box off. That way pi and other coding agents can read a dropped picture on the server: drop the screenshot, and its path is already in the prompt.

**Two-factor logins.** kscp runs without a window of its own, so it cannot prompt for a one-time code: a transfer whose login requires one ends with that reason, and its window shows the cure. Switch on **Share SSH connections if possible** on *Connection > SSH*: *Send File*, *Get File* and drops then ride on the terminal's open connection - no second login, no second code. A second window of the same session to the same host then rides on the first one too. Logging out in the first window keeps the connection while the others still use it; closing the first window ends it for all of them, and the warning before it closes reports how many sessions are affected. When the server allows no further channel on that connection (OpenSSH `MaxSessions`), a transfer starts once more on kscp's own login, and its window shows why.

**Directory-aware uploads (OSC 7).** Enable **Track remote directory (OSC 7 shell integration)** in **Connection > File-Transfer-Settings** and drag-and-drop uploads, *Send File*, *Start WinSCP* and *Start FileZilla* target your shell's **current remote directory** instead of your home directory. KiTTY++ reads the directory from the standard **OSC 7** sequence (`ESC ] 7 ; file://host/path BEL`) your shell emits on every prompt, validated strictly as data — an absolute path without control characters, never executed. It is the safe, data-only replacement for KiTTY's old "send file to the current directory" option, which was retired after that title-scan mechanism proved to be a remote-code-execution hole (CVE-2024-23749); sessions that used it are migrated to OSC 7 tracking automatically. Prefer a single hard-wired target? Use **Fixed remote upload directory** on the same panel (mutually exclusive with tracking). A few lines in your shell startup enable OSC 7 — see [docs/OSC-INTEGRATION.md](docs/OSC-INTEGRATION.md).

**How to enable:** kscp ships beside kitty.exe and is found at every start; the paths to WinSCP and FileZilla, the transfer port, the global download and upload folders and the notification switch are on **Application > KiTTY++ Settings > Transfers & Tools**. Per session: each tool has its own **Protocol:** and **Port:** on its own panel — kscp SFTP or SCP on **Connection > SSH > KSCP** (with the kscp options and the drag-and-drop switch), WinSCP's full list on **Connection > SSH > WinSCP** and FileZilla's four on **Connection > SSH > FileZilla**, each beside that tool's own options. With SCP, kitty.exe starts kscp in SFTP mode when the remote folder of an upload or the remote file of a download holds a character other than letters, digits and / . _ - ~ % (a download also * and ?), because SCP hands that path to the server's shell. An empty **Port:** shows the port in use in grey: the protocol's standard port — for SFTP and SCP the session's own port when the session is SSH, 22 otherwise, and for kscp the global transfer port before that; the fields take digits only. Where files go is on **Connection > File-Transfer-Settings**, and so is **Target override ([user@]hostname[:port]):** in its **Remote target** group (`SFTPConnect`) — the host WinSCP and FileZilla are pointed at instead of the session's own, with a port written into it winning over either tool's **Port:**.

<img src="docs/features/img/config_winscp_integration.jpg" width="585" height="497" alt="kscp, WinSCP and FileZilla integration">

### Binary compression

To keep the files small, KiTTY++'s executables are compressed with UPX, the Ultimate Packer for eXecutables. This shrinks the binary file size without changing how the program runs, so you get the same KiTTY++ in a more compact file. The compression is transparent in everyday use.

**How to enable:** No action needed: the shipped kitty.exe and kitty_portable.exe are UPX-compressed for a smaller download; identical uncompressed `*_nocompress.exe` variants are provided in the ZIP as a fallback.

(no screenshot)

### Clipboard printing

KiTTY++ lets you send text straight from the terminal screen to a printer. Use the mouse to select the section of text you want, then trigger the print action and the selected contents are sent to your printer device. It's a quick way to get a hard copy of command output, logs, or any on-screen text without saving a file first. You can also invoke it with the **Shift+F7** shortcut.

**How to enable:** System menu **Print clipboard** — sends the current clipboard contents to a printer.

(no screenshot)

### Start Cygwin or cmd.exe inside KiTTY++

KiTTY++ can host a Cygwin shell inside its terminal window through PuTTY's local-proxy mechanism and the small `cygtermd` helper. The helper is **not shipped**: build it from `contrib/cygtermd` with Cygwin's gcc (its README has the steps) and put `cygtermd.exe` in Cygwin's `/bin`. When launching `cmd.exe` this way, pick the matching code page in the Translation settings (or via the `-codepage` option); combined with the winpty tool it can also run `cmd.exe` or PowerShell. For a plain local command prompt without Cygwin, use a Local session (next section).

(no screenshot)

### Local programs (ConPTY)

**Local** is a connection type of kitty.exe: the session runs a program on this computer - cmd.exe, PowerShell, a WSL distribution - in the terminal window, through the Windows pseudo-console (ConPTY, Windows 10 1809 or later). A Local session is a saved session like any other: its own font, colours, window, logging, title and every terminal feature of KiTTY++.

**How to set it up:** Session panel, **Other:** → **Local**. The host box becomes **Command line**: the program and its arguments, e.g. `wsl.exe -d Ubuntu --cd ~` or `pwsh.exe -NoLogo`, empty = `cmd.exe`. The port box becomes **Start folder**: the folder the program starts in, empty = the user's profile folder (`%USERPROFILE%`). `%VAR%` is expanded in both when the session starts. Stored as `Protocol=conpty`, `LocalCommand` and `LocalFolder`. SSH's Remote command is not used. The SSH, Proxy, Telnet, Rlogin, SUPDUP and Serial panels leave the tree while Local is selected. Port knocking and Reconnect on the Connection panel do nothing for a Local session: a program that ends is not restarted on its own, a key pressed in the ended window starts it again.

**From the command line:** `kitty.exe -conpty` runs cmd.exe. `kitty.exe -e <program line>` runs that program - the rest of the command line, as typed: `kitty.exe -e wsl.exe -d Ubuntu`.

**What is different from a network session:** no proxy (workplace proxy mode included), no port knocking and no automatic reconnect - Restart Session starts the program again. When the program ends, the terminal shows `Process exited with code N`. The window title is the session name (else the program) combined with the title the program sets, as **Window → Title & Icon → Combine Host-Title and Window-Title** decides. The Windows Event Log records 200/201 with protocol `conpty` and the program as the host.

**What ConPTY changes on the way** (measured on Windows 11 26200): OSC 52, 7, 133, 9, 9;4, 777, 7501, 3008, 0 and 1337 pass unchanged, iTerm2 inline images (`OSC 1337 ; File=`) included. OSC 8 links gain an `id=`. OSC 1 and OSC 2 arrive as OSC 0, so the window title and the icon title are one title. Synchronized output (`CSI ? 2026 h/l`) has no effect: the pseudo-console moves it in front of the text. Sixel images, kitty graphics and far2l's extensions are dropped. Output after a far2l sequence is lost up to the next string terminator (`ESC \`). These are properties of Windows' pseudo-console, not of KiTTY++. For far2l, connect to the WSL distribution over SSH instead: with no pseudo-console in between, every sequence above passes. WSL stops a distribution about 15 seconds after its last `wsl.exe` program ends, sshd and its open SSH sessions included (measured with WSL 2.7.13). Keep it running with an open Local session, `wsl.exe -d <distribution> --exec sleep infinity` or `instanceIdleTimeout=-1` under `[general]` in `%UserProfile%\.wslconfig`. In a Local session, start far2l with `far2l --tty --nodetect=f` (or `export FAR2L_ARGS="--tty --nodetect=f"`). It then sends no extension sequences and works without the far2l clipboard, images and keys. A WSL distribution stays running while its Local session is open.

**When the program ends.** With *Close window on exit* at *Only on clean exit* (the default), a Local session's window closes only when its program ends with exit code 0. Any other code leaves the window open with "Process exited with code N" in the terminal and in the Terminal Window's Event Log. A WSL distribution stopped under the session, by `wsl --shutdown` or a WSL restart, ends `wsl.exe` with code 1.

**Shift+Enter and the kitty keyboard protocol in a Local session.** A program that detects the kitty keyboard protocol sends the query `CSI ? u` followed by `CSI c`. Windows' pseudo-console answers `CSI c` itself, before KiTTY++'s answer to the query arrives (measured with conhost.exe 10.0.26100). The pi agent sends the same query, then switches the protocol on (`CSI > 7 u`) and gets Shift+Enter. A program that sends the query but never switches the protocol on gets Shift+Enter as Enter. PowerShell shows a PC's version with `(Get-Item "$env:SystemRoot\System32\conhost.exe").VersionInfo.ProductVersion`. KiTTY++ has the protocol: once a program switches it on, Shift+Enter goes out as `CSI 13 ; 2 u` and passes the pseudo-console unchanged. Microsoft's own ConPTY package 1.25, the one Windows Terminal uses, passes `CSI c` on to the terminal. There the detection works. Until then: a session over SSH to the WSL distribution.

`kitty_pterm.exe`, the separate local terminal of earlier versions, is no longer shipped.

(no screenshot)

### File association

KiTTY++ can export the settings of your running session to a plain-text file with the **.ktx** extension, using the **Export current settings** item in the main menu. Once the **.ktx** file type is associated with KiTTY++, you can launch any saved session simply by double-clicking its file. This makes it easy to share ready-to-run sessions or keep handy shortcuts to the connections you use most. A .ktx file shows as "KiTTY++ session file" in Explorer, and KiTTY++ is offered under "Open with".

**A file from a download or a mail.** A .ktx file opened to connect (`-kload`, a double-click) whose entries run a program or write a file - a command run before the connection, a local proxy command, the ZModem commands, a session log - goes through Windows' zone policy first ("launch applications and unsafe files", with the file's Mark of the Web). Where the policy allows it, the file connects as before. Where the policy prompts, **Connection file from an untrusted place** lists those entries and takes the file with all of them or not at all. Where it refuses, the file is not opened. The box points to Unblock in the file's Properties, or to the administrator.

**How to enable:** run **`kitty.exe -fileassoc`**. As administrator it associates `.ktx` for everyone on the machine; run normally it does so for your account, and the machine-wide installation requests the rights itself. If another program already opens `.ktx`, that is reported and left alone — the same `-force`, `-user`, `-yes` and `-uninstall` options as [`-sshhandler`](#ssh-handler-urlos-integration) apply, including the exported `.reg` backup and the command that undoes the change.

(no screenshot)

### Inherit Default Settings

A session can be a stub: write a session file - or a registry key - with only what makes it different, for example `HostName` and `UserName`. Every setting it leaves out is filled in when it loads:

- **switch off** (the default): from the **built-in defaults**, as KiTTY and PuTTY always did;
- **switch on** - Application > KiTTY++ Settings > Storage & Backup > **Inherit Default Settings** (`[KiTTY] inheritdefaultsettings=yes`): from **Default Settings** (the top-level one), which works as a template in the background. Every setting is inherited, a user name and password kept there included - which is what makes stubs useful, and why ticking the box requires a confirmation first.

It applies to stored sessions in both stores, to session files opened directly (`-kload`, a double-click) and to klink, kscp and ksftp. **Saving such a session writes every field**, so it becomes a full session and the inheritance is gone: a later change to Default Settings no longer reaches it - unless **Save only non-default settings** is on.

**Save only non-default settings** (only with Inherit Default Settings; `[KiTTY] saveonlynondefaultsettings=yes`): a session save writes only what differs from Default Settings; a value set back to the default is commented out (`# TermWidth=80`). Default Settings and exports stay whole. **Comment out defaults** applies this once to every session (registry store: deletes the default values) after a question with the number of sessions it changes. Locked sessions stay as they are. A line starting with `#` or `;` is never a setting. Old KiTTY, PuTTY or a copy with Inherit off read missing keys with their own defaults.

Every session key with its type, values and default, and the changes since the previous release: [docs/SESSION-FILES.md](docs/SESSION-FILES.md).

**Session Lockdown keeps a stub a stub.** Session > Comment & Lock > **Session Lockdown** (session key `SessionLockdown=1`, off by default) blocks every write to that session's settings - Save, saving from a running window, `/save`, the remembered answers that save a session. Rename and move still work, and window positions and tags are still stored. A stub you write yourself can carry `SessionLockdown=1` from the start.

### Export all / Import all sessions

Beyond exporting a single session, KiTTY++ can move your **whole set of saved sessions** — and your named proxy definitions — between installs or machines. **Export all…** writes every saved session as a `.ktx` file into a folder you choose (plus a `Proxies\` folder for named proxies); **Import all…** reads them back from a folder. When you import into a store that already contains sessions or proxies of the same name, KiTTY++ puts up one question whether to overwrite them or import only the new ones, and then reports how many sessions and proxies were imported, kept, or failed. Both pickers are the modern folder dialog with an address bar you can paste a path into.

**The exported files get their own password.** Exporting puts up the question how the bundle should be protected, and the choice covers the sessions and the proxy definitions together:

- **a password you choose** — the files can then be imported on any PC. It is shown once when the export finishes, with a **Copy** button, because it is the only thing that opens them again. Importing requires it, calling it the *import password*; three wrong tries and nothing is imported at all.
- **this PC only** — no password. The files are encrypted with Windows DPAPI and can only be imported with the same Windows account on the same PC. Importing such a bundle requires nothing; opened on the wrong PC or account it reports that plainly, rather than importing sessions with blank passwords.

This password belongs to the exported files alone. It is **not** your master password, and exporting changes nothing about the sessions saved on your machine — before 0.84.1.65 exporting quietly turned the password you typed into a master password for your own store, which is no longer the case. Imported passwords are always re-protected by the store they arrive in: Windows DPAPI in the registry, your master password in a portable install.

**Rolling sessions out from a script.** If you generate `.ktx` files yourself rather than exporting them, you can put a password in the clear and have KiTTY++ take it exactly as written:

```
Password\PLAIN:hunter2\
```

The `PLAIN:` marker states "this is the password, do not try to decode it". Without it, an unmarked value has to be guessed at — KiTTY++ still reads the encrypted form used by old KiTTY versions, and a cleartext password that happens to look like one would be mangled. KiTTY++ never writes `PLAIN:` itself, and the value is re-protected by the destination store the first time that session is saved. A file containing one is a cleartext password until it is imported: treat it like any other secret and delete it afterwards. It works for `ProxyPassword` too.

**How to enable:** Use the **Export all…** / **Import all…** buttons in the Session panel of the configuration box, or the command-line options for scripted or new-PC setups:

| option | meaning |
| --- | --- |
| `-exportall <dir>` | export every saved session and named proxy into `<dir>` |
| `-importdir <dir>` | import everything from `<dir>` |
| `-bundlepwfile <file>` | the bundle password, read from the **first line** of `<file>` |
| `-bundlethispc` | export without a password, for this PC and account only |

Exporting needs one of the last two — without them it refuses rather than protecting the files more weakly, and importing a password-protected bundle without `-bundlepwfile` refuses instead of stopping for a prompt. The password is never taken from the command line itself, where it would be visible in the process list, in Task Manager and in shell history; a password file is readable by anything running as you, so put it somewhere sensible and delete it afterwards.

(no screenshot)

### ZModem file transfer

KiTTY++ integrates ZModem support (originally from LePuTTY) so you can transfer files directly over an interactive terminal session. With the rz/sz helper tools in place, you trigger a receive or upload straight from the menu and move files to and from the remote host without opening a separate file-transfer client.

**KiTTY++ does not implement the protocol itself and ships no transfer programs.** It drives the `rz`/`sz` helpers you point it at, so the feature needs those binaries before it can do anything. The usual implementation is **lrzsz** ([upstream](https://www.ohse.de/uwe/software/lrzsz.html), [source](https://github.com/UweOhse/lrzsz)) — GPL, distributed separately from KiTTY++; Windows builds of it come from third parties, so treat them as you would any other downloaded binary. Until a helper is configured its menu entry stays greyed and shows the missing one.

**ZModem through WSL.** A PC with the Windows Subsystem for Linux needs no Windows build of lrzsz. Install it in the distribution (`sudo apt install lrzsz`), set both helper paths to `C:\Windows\System32\wsl.exe` (**Application > KiTTY++ Settings > Transfers & Tools > ZModem**), and put `-e rz` and `-e sz` in front of the session's rz and sz options (**Connection > ZModem**); with the defaults they read `-e rz -e -v` and `-e sz -e -v`. `wsl.exe` is listed in a Windows catalog, so it starts without the helper confirmation. A changed or planted `wsl.exe` is not listed and gets the confirmation.

**How to enable:** On by default — set the rz/sz helper paths once for this PC on **Application > KiTTY++ Settings > Transfers & Tools > ZModem** (`rzcommand`, `szcommand` in `[KiTTY]`) and the Tools menu offers **ZModem Receive / Upload / Abort** (Receive needs `rz`, Upload needs `sz`; they are configured independently). The session's **Connection > ZModem** panel holds the options only; received files land in the folder set on **Connection > File-Transfer-Settings**. `zmodem=no` in `[KiTTY]` hides the session panel's settings and the menu entries.

<img src="docs/features/img/config_zmodem.jpg" width="585" height="497" alt="ZModem file transfer">

### File transfers over the session (kitten transfer)

KiTTY++ implements the terminal side of kitty's file-transfer protocol (OSC 5113). Files travel inside the terminal byte stream itself, so a transfer works wherever the terminal works: through a jump host you logged in from, across nested `ssh` hops, over telnet or a serial line — places kscp, WinSCP or FileZilla cannot reach because the far end is not a host they can connect to. Everything is base64 in the stream, so it is slower than a direct copy; it is for the cases where there is no direct copy.

**What the far end needs.** The other side is the `kitten` program that ships with the kitty terminal, kitty 0.30 or newer (the `kitten` binary exists since 0.28, its `transfer` command since 0.30), installed on the host whose files you move — the host you are logged in to, however many hops away. It does not need kitty itself, a graphical session or the `KITTY_WINDOW_ID` variable; the plain binary is enough. Without root, on any Linux or macOS: the installer from [sw.kovidgoyal.net](https://sw.kovidgoyal.net/kitty/binary/), `curl -L https://sw.kovidgoyal.net/kitty/installer.sh | sh /dev/stdin dest=$HOME/kitty-bin launch=n`, leaves `~/kitty-bin/kitty.app/bin/kitten`. For your own account keep it under your home and put it on your `PATH`; for every user on the host copy the file, never link it (a link into a home directory is unreadable for other users): `sudo install -m 755 ~/kitty-bin/kitty.app/bin/kitten /usr/local/bin/kitten`. That one static executable is the whole requirement and can be copied alone to any machine, for example with ZModem or kscp. Distribution packages, where the package is 0.30 or newer: Debian/Ubuntu `sudo apt install kitty` (installs `kitten` beside it; Debian 12 ships 0.26.5, which has neither); Fedora/RHEL `sudo dnf install kitty`; Arch `sudo pacman -S kitty`.

**Using it.** To send a file from the host to this PC, run on the host `kitten transfer report.pdf ~/` — the destination path is required by `kitten` but ignored here: the file is saved under its own name in the download folder. Several files or whole folders work the same way (`kitten transfer ./photos ~/`); a folder arrives with its structure. To fetch a file from this PC to the host: `kitten transfer --direction=upload ~/report.pdf .` — the first path is the file on this PC, named relative to the upload folder (`~/report.pdf`, `report.pdf` and `/report.pdf` all mean the upload folder's `report.pdf`), the last path is where it goes on the host. A full local path is written `/C:/Users/you/file` and is served only while **Allow full path Upload-Requests** is on (off by default); otherwise that file is refused and the others continue. A folder is fetched recursively.

**The permission dialogs.** Nothing moves until you agree, and neither dialog stops the terminal: both are modeless, so the session keeps running, drawing and taking input behind the question. Files arriving are announced by a dialog titled *KiTTY++ File Download request*: *The remote host wants to send files to this computer* with the folder they will land in. **Allow** (the default) lets the transfer run into that folder; **Change folder...** opens the folder picker on it and a picked folder is an Allow into that folder for this transfer; **Deny** refuses it and `kitten` reports *Permission denied*; closing the dialog or pressing Escape means Deny. Files leaving get a dialog of their own, *KiTTY++ File Upload request*: one line per file that would leave, with its full local path and a checkbox in front of it (all checked at open), and above the list the number of files and their total size; a requested folder is walked before the dialog opens, so every file inside it is listed. **Allow selected** sends the ticked files — each unticked one is refused when the host requests it, and `kitten` shows *Permission denied* for that file; **Deny** refuses them all. A requested name that does not exist on this PC is listed too, marked *- not found* and unticked: select it and **Locate...** opens the file picker, and the file you pick takes that row's place and is sent under the name the host requested. The window can be resized in both directions. How often the dialog appears for files arriving is set on **Connection > File-Transfer-Settings** — *Ask every time* (default), *Ask once per session*, *Never ask*. A transfer request is an escape sequence, so with the last two any output that carries one can write files into the download folder without a dialog. Files a transfer brings carry no Mark of the Web, as files copied with scp do not. A request to read files from this PC always shows the dialog. **Always open Save Dialog** on the same panel opens the folder picker before the first file of a transfer; cancelling it refuses the transfer. **Max transfer size (MB)** caps one arriving file (default 1024, `0` = no limit); a session follows the global default of *Transfers & Tools > OSC 5113 (kitten)* until it sets its own. A finished transfer, in either direction, raises a tray balloon unless **System notification on finished up-/download** on *Transfers & Tools* is off (`transfernotification` in `[KiTTY]`).

**What KiTTY++ refuses.** Any path that would leave the download folder (files arriving) or the upload folder (files leaving): `..` components, a backslash, a drive letter in a file name, characters Windows does not allow, reserved device names (`CON`, `NUL`, `COM1`...) — the file is refused with an error the host shows and the rest of the transfer continues. A name that already exists gets ` (2)`, ` (3)`... appended; nothing is ever overwritten, and an unfinished file is deleted, not kept. Symbolic and hard links are refused in both directions (`ENOTSUP`); a folder is copied without the links inside it. kitty's password bypass (`--permissions-bypass`) is ignored, the dialog appears anyway. rsync delta transfers (`--transmit-deltas`): a file sent to this PC is transferred whole instead, a file fetched from this PC with that option is refused — leave the option off. Compression is supported for files arriving; files leaving are sent uncompressed inside the compressed framing the host requested.

The Terminal Window's **Event Log** records every transfer: the request, each file with its final path and size, refusals with the reason, and the end or cancellation.

**How to enable:** Nothing on this side beyond the *OSC 5113 (kitten transfer)* group and the two folders on **Connection > File-Transfer-Settings** (download folder: empty = the global folder of *Transfers & Tools*, else your Downloads folder; upload folder: empty = the global *Default Upload Folder*, else your Documents folder) and the global defaults on **Transfers & Tools > OSC 5113 (kitten)** (`transfermaxmb`, `transferfullpath` in `[KiTTY]`); `kitten` on the host.

(no screenshot)

### Menu key shortcuts definition

KiTTY++ lets you assign a keyboard shortcut to almost any item in its main menu, so you can trigger actions like opening the connected text editor, printing the screen, running a local command, sending or receiving files, or toggling full screen without reaching for the mouse. Each action has a sensible default shortcut (for example, the editor opens with SHIFT+F2 and the local command box with CONTROL+F5), and you can override any of them to fit your own habits. This is handy for keeping frequently used commands a single keystroke away.

**How to enable:** Define key shortcuts in the kitty.ini `[Shortcuts]` section (e.g. `editor=`, `print=`, `input=`, `inputm=` ...; the full commented list is in `kitty.ini.example`).

The terminal window's menu shows each entry's key beside it - Duplicate Session, Change Settings, Transparency +/-, Font +/-, Always on Top, Full Screen and the others with a key bound - and drops the keys while the shortcuts are switched off. Full Screen without a key of its own shows **Alt+Enter** while the session lets that key toggle it.

**Syntax:** modifiers in braces, then the key — `{CONTROL}`, `{SHIFT}`, `{ALT}`, `{ALTGR}`, `{WIN}` combined freely, followed by a single letter/digit or a named key (`{F1}`…`{F12}`, `{RETURN}`, `{SPACE}`, `{TAB}`, `{HOME}`, `{END}`, `{DEL}`, …). For example, to make **Ctrl+N duplicate the current session**:

```ini
[Shortcuts]
duplicate={CONTROL}N
```

Other popular targets: `opennew=` (new session), `changesettings=`, `fullscreen=`, `visible=` (always on top), `protect=`, `rollup=`, `eventlog=`. Setting `shortcuts=no` in `[KiTTY]` disables the whole shortcut layer.

Two of these open KiTTY++'s *send-text* boxes: `input` (default CTRL+F8) pops up a one-line box and `inputm` (default SHIFT+F8, with CTRL+SHIFT+F8 as a fixed alias) a resizable multiline box pre-filled from the clipboard when it opens. The multiline box does not block the session behind it. One is open at a time. Text is composed locally and sent to the terminal only when you confirm (OK, or SHIFT+RETURN in the multiline box; if you select part of the text, only the selection is sent) — handy on slow links, and for sending a multi-line snippet as one block. In the one-line box, a line starting with `/` is a KiTTY++ *internal command* executed locally instead of being sent — type **`/help`** for the full list; e.g. `/size` and `/wintitle` toggle the title-bar decorations at runtime, `/save` writes the live settings back to this window's saved session, `/savenew <name>` saves them as a new session and switches the window to it. The complete reference for every internal command — arguments, persistence, sharp edges — is in [docs/COMMANDS.md](docs/COMMANDS.md).

<img src="docs/features/img/menu_usercommands.png" width="672" height="601" alt="User commands with their Ctrl+Shift shortcuts in the terminal menu">

#### The shortcut editor

Application > KiTTY++ Settings > Keys & Mouse > Shortcuts edits both halves of `[Shortcuts]` without a text editor. **Shortcuts for KiTTY++ actions** lists every action - all 63, assigned or not - with the key it has; click a row, press the new combination in the **Key:** field (Backspace clears it; an empty key disables the action) and **Save**, or **Default** to put the built-in key back. **AutoText Shortcuts**, on the **AutoText** leaf under Shortcuts, lists the key combinations that type a text (`list` and its `{KEY}=text` lines): click a row to change its key or text, **Delete** removes it, **New** starts a fresh entry, the text takes the same escapes as the file (`\n`, `\t`, `\h`, `\p`, `\s05`, `\\`). The text is sent followed by Enter unless it already ends in `\n`; a text ending in a backslash is sent without the Enter, and that backslash is not typed. A combination that is already used - by another action, by a typing key, by one of KiTTY++'s fixed keys (Ctrl+Shift+F8, Ctrl+Shift+F12) or Alt+F4 - is refused with a message showing the holder; Ctrl+Shift+letter is allowed and the panel states which user-command slot it takes. Every save writes kitty.ini in the `{CONTROL}{SHIFT}{F4}` syntax and is live at once in every open window; with a read-only kitty.ini the buttons report that instead of dropping the edit. Every command of the terminal window's menus has an action, except About, Help and Exit. The key of **Shortcuts on/off** also works while the shortcuts are off: it switches them on again. The five keys that used to be fixed in code are ordinary actions now, with their old keys as defaults: `transparencyup` (Ctrl+Up), `transparencydown` (Ctrl+Down), `fontup` (Ctrl+Num+), `fontdown` (Ctrl+Num-) and `fontreset` (Ctrl+Num 0, the font size back to the session's setting).

### PuTTY masquerade mode (KiClassName)

KiTTY++ can impersonate PuTTY for the benefit of external tools that only know PuTTY. With `KiClassName=PuTTY` set, the Win32 window class and the window/dialog titles become **PuTTY**, and sessions, host keys, and the jumplist are read from **and written to** PuTTY's registry hive (`Software\SimonTatham\PuTTY`) instead of KiTTY++'s own. klink, kscp and ksftp read the same switch and use the same hive, so `-load` finds the sessions kitty.exe saved and a transfer checks the host keys kitty.exe stored. That makes KiTTY++ a drop-in replacement wherever tooling is hard-wired to PuTTY: window/connection managers that find or embed windows by the `PuTTY` class name, automation that matches "PuTTY" window titles, and tools that provision sessions into PuTTY's registry before launching the terminal — all work unmodified while you keep KiTTY++'s features. Note you do **not** need this just to *see* an existing PuTTY installation's sessions: KiTTY++ already lists sessions from PuTTY's hive alongside its own (read-only) by default.

**How to enable:** set `KiClassName=PuTTY` in the kitty.ini `[KiTTY]` section (takes effect at startup, for all windows). For a one-off or per-shortcut override, the `-classname <name>` command-line switch sets the window class of a single window instead.

(no screenshot)

### New command-line options

KiTTY++ extends PuTTY's command line with a long list of extra switches, letting you control nearly every feature when launching from a shortcut, script, or the Run dialog. You can open a session straight in full screen or in the system tray, edit a session's settings, load a portable `.ktx` configuration, set a title, icon, password, or window class name, generate SSH keys, or disable individual features on the fly. All of PuTTY's original command-line options keep working alongside these additions.

**How to enable:** run **`kitty.exe -help`** (also `--help`, `-h`, `-?`) for the current list, printed at the prompt you typed it in. Frequently used ones: `-loginscript`, `-fileassoc`, `-sshhandler`, `-launcher`, `-edit`, `-kload`, `-classname`, `-title`, `-send-to-tray`, `-fullscreen`, `-quickconnect` (the configuration box on Default Settings, ready for a host), `-winscp` / `-filezilla` (with `-load <session>`: the session in WinSCP or FileZilla, no terminal window), `-winname <name>` (a name for the window), `-winslot <n>` (the number in an unnamed window's `%KITTY_WINDOW%`), `-noconfirm` (close the window without the "Are you sure?" prompt — handy for scripted launches; it does not affect the SSH host-key or weak-crypto security confirmations) and `-hwndparent <handle>` (embed the terminal as a child of another application's window, so connection managers such as **mRemoteNG** and **Remote4Support** can host KiTTY++ in their own tabs — pass the host window handle as a decimal number). A host can also be given as a URL: `kitty.exe ssh://[user@]host[:port]`, or `kitty.exe kitty://<saved session>`.

(no screenshot)

---

### When this Windows Version is too old for something

KiTTY++ runs on old Windows on purpose, and the features that need a modern one — dark mode, Windows Hello, per-monitor DPI, encrypted memory for secrets — are looked up while it starts rather than demanded of the loader. A Windows that does not have them still runs KiTTY++; those features simply do not happen.

The failure mode that creates is a bad one: a feature that quietly never works looks exactly like a setting that will not stick. So KiTTY++ reports which ones they are — **one line in the terminal when a session opens**, listing what is unavailable, and the **full list in the Terminal Window's Event Log and in the Windows Event Log** (Application log, source KiTTY++, event 902), with the API and DLL behind each, for whoever is diagnosing.

The line is worth reading once and not thereafter, since the answer is a property of the machine. `warnmissingfeatures=no` under `[KiTTY]` in `kitty.ini` — or the checkbox on **Application > Security** — stops it. The line in the Terminal Window's Event Log and event 902 in the Windows Event Log (Application log, source KiTTY++) are written either way.

Windows' Application log gets the list as event 902 at the start of every program of the suite: kitty.exe in every mode, kageant, kittygen, kittygen-cli, klink, kscp and ksftp. It lists what the program looked up by then.

**How to enable:** on by default. **Application > Security**, *"Report missing Windows features in terminal"*.

(no screenshot)

### A crash leaves a note worth attaching to a bug report

When any program in the suite dies of a crash, it writes `kitty_crash.log` beside its executable (or into the temp directory when the program runs from read-only media): which program and version, which Windows, the exception code, and where it happened as module plus offset, with a scan of the stack for return addresses. That is what a useful crash report needs, so **if you file an issue about a crash, please attach the file**.

It is safe to share. The log contains no session content, no key or password material and no paths — module names are recorded as bare file names, so not even your Windows user name appears in it. If nothing is writable at all, no log is written and the crash proceeds as it would have anyway; nothing about this changes a healthy program.

**How to enable:** always on. There is nothing to configure.

(no screenshot)

### A 32-bit build

Every program in the suite is also built for 32-bit Windows and ships as its own download — a ZIP, plus an ISO of both builds for mounting into a virtual machine. It is the build for systems a 64-bit binary cannot reach; on 64-bit Windows the regular packages are the ones to use.

**How to enable:** download the `-32bit` package instead.

(no screenshot)

### The programs refuse to start under a foreign name

Every KiTTY++ program checks its own file name at startup and exits if that name does not begin with the program's own name: `kitty.exe` and `kitty_portable.exe` want `kitty` or `putty`, `klink.exe` wants `klink` or `plink`, `kscp.exe` `kscp` or `pscp`, `ksftp.exe` `ksftp` or `psftp`, `kageant.exe` `kageant` or `pageant`, `kittygen.exe` and `kittygen-cli.exe` `kittygen` or `puttygen`. The PuTTY name is accepted for each because a tool that expects `putty.exe` or `plink.exe` is routinely pointed at a renamed KiTTY++, and that has to keep working. Only the beginning of the name is checked and case does not matter, so a browser's duplicate `kitty (1).exe`, a version-named copy `kitty-0.85.exe`, `kitty_nocompress.exe` and `klink2.exe` all start normally.

Under any other name the windowed programs show one message box and exit, and the command-line tools print one line to stderr and exit 1:

    Renamed executable: this program runs only as kitty*.exe. Found: 6bovxvce.exe

Every refusal is also event 900 (the check, the finding, the program file) in the Windows Event Log (Application log, source `KiTTY++`). Where there is nobody to click that box — a scheduled task, a service, a session with no desktop — that event is the only report. The command-line tools write it as well as the stderr line, so an unattended job that stops for this reason still reports why.

A signed tool that circulates under throwaway file names is what abuse of a legitimate binary looks like, and detection heuristics score it as such. Keeping the name recognisable costs you nothing and takes that use away. It is a nuisance bar rather than a security boundary: whoever keeps the name is unaffected, and the check can be removed at the cost of the signature. Nothing in KiTTY++ keys a mode on the file name, so no feature depends on renaming anything.

A downloaded release build also checks its own signature at startup, right after the name. It refuses to run on three findings and no others: the file was modified after it was signed, the signature was removed outright, or it was re-signed by somebody else. The message states which:

    Signature check failed: this program is not signed by its publisher. Found: bad digest

It never refuses because a machine is unable to judge. An old or unpatched Windows that does not know the signing algorithm, cannot read the signature at all, does not hold the root certificate, or has no revocation data — Windows XP and an offline Windows 7 among them — cannot form an opinion, and KiTTY++ starts normally there. So does a machine whose own policy distrusts the certificate: that reveals something about the machine, not about the file. Nothing is fetched from the network for this, and the Windows version is never consulted: the check puts the question to Windows and acts on the answer. Builds you compile yourself carry no signature and no check.

Where Authenticode cannot judge, **every release file of both widths** has a third check that needs no Windows crypto at all: every shipped program carries a stamp — the SHA-256 of the file as it was released, signed with an Ed25519 key — and all eight (`kitty.exe`, `kitty_portable.exe`, `klink.exe`, `kscp.exe`, `ksftp.exe`, `kageant.exe`, `kittygen.exe`, `kittygen-cli.exe`) verify it at every start with KiTTY++'s own SHA-256 and Ed25519 code, which run on Windows XP as they do anywhere else. Where the stamp sits depends on the file: in its own PE section normally, and appended to the PE overlay for the two UPX-compressed 64-bit files, because packing does not keep the section. Both are read by the same routine, and Authenticode seals either. A file that no longer matches refuses to start with one message stating the finding (event 900 in the Windows Event Log (Application log, source KiTTY++)):

    Integrity check failed: this program file was changed after its release. Found: modified

`modified` is a file whose bytes differ from the stamp; `bad stamp` a stamp whose signature is not ours (an edited file whose hash somebody recomputed lands here — the stamp cannot be remade without the private key); `no stamp` a release file that was never stamped; `truncated` a file shorter than what was stamped. A fresh key pair is generated for every release and the private key is destroyed once the files are stamped, so no long-lived secret exists and no one stamp works across releases. When the check itself cannot run — the program cannot read its own file — a program somebody can see starts anyway. One that nobody can see (no desktop, or `kitty.exe` started hidden) refuses with `cannot check`, in the Windows Event Log (Application log, source KiTTY++) only. Like the two checks before it this is a nuisance bar and not a security boundary: whoever removes the check code gets a working file, but a fresh one per release. Builds you compile yourself carry no stamp and no check.

(no screenshot)

### The application notification

One note for the whole installation, shown to whoever starts KiTTY++: a house rule, a maintenance window, a reminder that this PC reaches production.

It appears in the small notice window near the clock, raised by the first window each KiTTY++ process opens — the terminal, the launcher or the configuration window. It never takes the focus and has no timeout: it stays until it is clicked, so it can be read in your own time and it does not stand between you and the session. Only one copy is on the desktop at a time, so half a dozen KiTTY++ windows opened together do not stack up half a dozen notices.

It also survives the traffic around it. Another notice from the same process — an update is available, the saved-session list is showing an older KiTTY++'s sessions, the agent answering is not one KiTTY++ recognises — takes the screen for its few seconds and then hands it back, and the note is there again, still waiting to be clicked.

*"Show once while the launcher runs"* changes what a click means. Off, a click only takes the note off this desktop and the next KiTTY++ started shows it again. On, a click records that the note has been read: the process that clicked remembers it, and so does the session launcher when one is running, so nothing shows that note again for as long as either is there — and editing the note makes it a different note, which is shown again.

Earlier versions kept the same note in the registry and displayed it in a message box at every start, which had to be clicked away before anything happened. That value is still the note, so an installed KiTTY++ keeps what it had.

**How to enable:** **Application > Security > Application Notification**, *"Notification:"*. Empty displays nothing. Stored per installation (`[KiTTY] notes` in `kitty.ini`, one line with `\n` for a line break; `notesonce` is the checkbox), not per session.

(no screenshot)

### Where the helper programs live

KiTTY++ drives programs it does not contain: **WinSCP** or **FileZilla** for a graphical file transfer of the session you are on (`WinSCPPath`, `FileZillaPath` in `kitty.ini`; the Tools menu offers each only while its executable exists), **kscp** for uploads and *Get file*, and **rz** / **sz** for ZModem transfers inside the terminal.

Where those are installed is a property of the PC, not of a connection — the same session opened on your laptop and on a colleague's machine should not need two different paths. So the paths live in `kitty.ini` and are shared by every session, and the settings that *are* per session — which protocol and port each tool uses, where downloads go — stay on the session's own panels.

**Helper programs are checked before they receive the session's login.** `kscp.exe` and `klink.exe` beside `kitty.exe` start only as the KiTTY++ programs of this release. Another kscp, PuTTY's pscp, rz and sz start at once when they carry the KiTTY++ signature. Windows' own programs (such as `wsl.exe` for ZModem through WSL) start at once when a Windows catalog lists them. Otherwise a box shows the file and its signer the first time. Yes remembers that exact file (`[TrustedHelpers]`). A file with a broken signature is not started. A helper refused, allowed or declined is event 906 in the Windows Event Log (Application log, source KiTTY++).

**Environment variables in paths.** Every file and folder setting - the helper paths above, the download and upload folders, a session's log file, key file, background image and bell sound, and `sav=` - may contain Windows environment variables such as `%OneDrive%` or `%USERPROFILE%`: `%OneDrive%\Kitty-Logs\&H.log` logs to OneDrive on every PC. The variable is resolved when the file is used; the setting keeps it as typed, and an unknown `%name%` stays as written (cyd01/KiTTY#472).

**How to enable:** **Application > KiTTY++ Settings > Transfers & Tools**, then the WinSCP, FileZilla and ZModem leaves under it. Where files land and whether the far end may start a transfer is per session: **Connection > File-Transfer-Settings** (local download folder, "Always open Save Dialog", permission for transfers started by the far end). **Tools > Get File (kscp)...** fetches a remote file into that folder; a path on the clipboard is checked and filled in.

**FileZilla and the password.** FileZilla cannot read a password from a private file the way WinSCP does, so the session's **Connection > SSH > FileZilla** panel offers the choice: *Ask in FileZilla* (default; FileZilla prompts for it) or *Temporary configuration* (the password in FileZilla's own base64 form). Either way FileZilla starts on one predefined site in a private temporary file: user, host, port and the folder to open, so a user name with `@` or `\` reaches FileZilla as it is. KiTTY++ deletes the file as soon as FileZilla has read it, at the latest after a minute. The site entry also carries the session's key file, from **Start FileZilla** and from the launcher's **Open in FileZilla**: FileZilla prompts for the key's passphrase itself. When no site entry can be written (no temporary folder, or the write fails), FileZilla gets the address only and prompts for the password. The Terminal Window's Event Log records it. A session saved with the former *Command line* choice gets the temporary configuration. The preferred way is an SSH key served by the agent, which needs no password at all.

(no screenshot)

### A note on a session

A saved session can carry a free-text note: what the machine is for, who owns it, the change ticket that had you connect to it — the sentence you would otherwise keep in a file beside the session list.

It is stored with the session like any other setting, so it travels through **Export all / Import all** and survives a rename. It is never sent to the host.

**Links in the comment open with a click.** The Session panel shows the selected session's comment in the box under the session list. Web addresses (`http://`, `https://`, `ftp://`, `www.`), `file://` links and UNC paths (`\\server\share\...`) are underlined there and open with a click in the program Windows has registered for them - a wiki page in the browser, a document in its program, a folder in Explorer. A path with blanks goes in double quotes or angle brackets: `"\\srv\docs\my runbook.pdf"`. Enter opens the first link. The right-click menu copies a link or the comment in full. A long comment scrolls.

**How to enable:** **Comment** at the foot of the configuration tree.

(no screenshot)

### The configuration window remembers how you use it

Eight behaviours of the configuration window itself:

- **The title shows the program.** The configuration window is titled
  "KiTTY++ Configuration" (Change Settings: "KiTTY++ Reconfiguration"); a
  renamed class (`KiClassName`) keeps its own name in the title.
- **It opens where you left it, for each monitor layout**, and always fully
  on a screen; its size is the one you dragged it to (`[ConfigBox]
  windowwidth` / `windowheight`). The same memory serves Manage Sessions,
  kageant's key list and agent log, and the About boxes; a portable copy
  keeps it in `kitty_windowpos.ini` beside the exe.

- **The Category tree keeps your folds.** Any category you fold - closed or
  open - stays that way the next time the window opens, whatever the
  `categoryexpand` default sets; putting it back to the default forgets it.
- **The loaded session's name is always in sight**, right-aligned in the
  title strip above the panel, so you know whose settings you are looking at
  wherever you are in the tree.
- **Help never answers with a beep.** The context-help click (the `?` in the
  title bar) on a spot with no topic of its own opens the manual at the
  current panel's topic instead. The help window opens as an ordinary window,
  not pinned in front of the configuration box, so the two sit side by side.
- **Named proxy pre-sets load from the Proxy panel itself** — a chooser and a
  Load button at the foot of **Connection > Proxy**, replacing the separate
  picker window.
- **SUPDUP and Rlogin can leave the tree.** Clear **Display SUPDUP** or
  **Display Rlogin** under Application > Config Window > Tree Navigation
  (`[ConfigBox] supdup=no` / `rlogin=no`) and that Connection panel is no
  longer listed - except while the session in the box uses the protocol, so
  such a session stays editable.
- **Delete requires a confirmation.** The Delete button, the list's Delete
  menu item and the Del key share one question; Application > Config
  Window > Session Panel > "Require confirmation before deleting a session"
  (`[ConfigBox] confirmdelete`, on by default) turns it off.

(no screenshot)

### The KiTTY++ Settings tree

Every setting of the program itself - not of a session - has a panel now,
under **Application > KiTTY++ Settings**: where settings are kept and how many
backups are held (*Storage & Backup*, with a *KiTTY.ini* leaf that shows the
configuration file read-only, follows it on disk, offers the shipped
kitty.ini.example beside it for copying, and hands editing to your editor
with a warning), the colour theme, the shared window position and the icon
library (*Appearance*), keys and mouse with a *Shortcuts* leaf, typing
automation and broadcast (*Automation*), *Terminal* (the title bar, the
renderer, the frame pacing, the feature switches) with a *Font Fallback* leaf
for characters the terminal font lacks and a *Printing* leaf, the
auto-reconnect master switch and in-line confirmations (*Reconnect & Prompts*),
file-transfer helpers (*Transfers & Tools* with *WinSCP* and *ZModem*), the
*Launcher*, and *System*. Each leaf states where its values are kept, and every
change is saved as you make it - the footer line on each panel states that. Before
this, most of these could only be changed by editing `kitty.ini` or the
registry by hand.

**System** shows which program Windows hands `telnet://`, `ssh://`, `kitty://`,
`putty://` links and `.ktx` session files to - this KiTTY++, another KiTTY, some
other program, or nobody - and offers three buttons that each require a confirmation before
writing: register this program, register and take over entries other programs
own (each backed up to a `.reg` file first), and unregister. They do what
`-sshhandler` and `-fileassoc` do from the command line. A checkbox, *Add this
KiTTY++ folder to the user PATH*, makes `klink`, `kscp`, `ksftp` and the other
tools callable by name from any newly opened shell.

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

How to install the template, deploy it in a domain or with Intune, set the
values from a script, what users see: [docs/GROUP-POLICY.md](docs/GROUP-POLICY.md).

![Application > Security, the Hardening group set by policy](docs/features/img/policy_held_security.png)

### A portable copy, and back into the registry

**Application > Migration > KiTTY++ Storage** moves a whole store between the
registry and a folder. **Make a portable copy** writes `kitty.exe` with its
companion programs, a `kitty.ini` holding every setting plus `savemode=dir`,
and the sessions, named proxies and host keys into a folder you pick; the
saved passwords are re-protected for the copy under a master password you
choose (required once per start; the copy works wherever the folder goes) or for
this PC only. Run `kitty.exe` from that folder and it uses those files and
never the registry - on a stick, in a synced folder, on another PC. The
registry stays as it is. **Take a folder store into this registry** does the
reverse, as a merge: what the folder holds replaces the registry's version,
what it does not hold stays. From the command line: `-portablecopy <dir>` and
`-takefolder <dir>`, with `-bundlepwfile` / `-bundlethispc` for the password
choice.

(no screenshot)

### A session note at login

The **Comment** a session carries (Session > Comment) can be printed into the
terminal once the login has succeeded, framed as a *KiTTY++ session note* -
what the machine is for, who owns it, what to remember before typing. The
checkbox *Notify the user at login* on the Comment panel is on by default;
untick it for a session whose note is for your eyes only.

(no screenshot)

## Bonus

### Hidden text editor

KiTTY++ includes a small built-in text editor that is tied to your terminal window. It gives you a simple scratch area where you can compose or paste text before sending it to the running session, which is handy for preparing multi-line commands or notes without typing them straight into the terminal. Anything you write in the editor can be sent directly to the active session.

**How to enable:** Use terminal **Tools > Open mNotepad**, or press **Shift+F2** to open the built-in editor (**Ctrl+Shift+F2** opens it pre-filled with the clipboard). Use **Send (F12)**, **Ctrl+Enter**, or the editor's **Send** menu item to send text to the parent KiTTY++ session. If text is selected, the selection is sent; otherwise mNotepad sends the current line/block according to the delimiter selected in its **Delimiter** menu. The editor font is DPI-scaled on high-DPI displays.

(no screenshot)

---

## Differences vs classic KiTTY: retired and revived kitty.ini settings

A settings audit of this 0.84-based port found a number of classic kitty.ini keys
that were still parsed but had lost their effect (their consumer was never
forward-ported, was superseded, or never worked upstream either). Rather than let
them silently pretend to work, each was either removed entirely or brought back
as a working feature.

**Missing a retired setting?** If a key listed below mattered to your workflow,
please [open an issue](https://github.com/hknet/KiTTY/issues) — several keys were
revived on request exactly that way, and where feasible we will restore the
wiring of a requested feature too.

**Revived — these keys work again, properly wired (some for the first time in
the port):**

- `[ConfigBox] dblclick=start` — a double-click on a saved session acts like the
  Start button: the session launches in a new window and the config box stays
  open (`open`, the default, keeps stock behaviour).
- `[ConfigBox] noexit=yes` — closing a window that ran a connected session
  reopens the configuration box, so you land back in the session picker. Fixed
  vs classic: a window that never connected (e.g. a cancelled config box) exits
  normally, and nothing respawns during system shutdown.
- `[KiTTY] scriptmode=no` — master off-switch for the RuTTY script engine (the
  session auto-script and the "Run script file" menu entry).
- `[KiTTY] scriptbridge=no|inbound|prompt` — other programs drive the script
  engine over `WM_COPYDATA` (see Script bridge above), default `no`.
- `[KiTTY] size=yes` — appends the live terminal size `[cols x rows]` to the
  window title, updated as you resize, on a maximised window too.
- `[KiTTY] wintitle` — KiTTY's title decorations, reimplemented safely: the
  size suffix plus the `(PROTECTED)`, `(ONTOP)`, `(BROADCAST)` and `(RESTRICTED)` status markers and a program's reported status (`(45%)`, `(working)`, `(blocked)`, `(failed)`, `(done)`), refreshed live
  when the state changes. `wintitle=no` gives plain stock titles. **Security
  note:** in classic KiTTY this same title machinery also *parsed* titles for
  `__xy` remote commands — that channel stays removed; decoration here is
  strictly one-way output.
- `[KiTTY] autostoresshkey` — revived with a narrower meaning: classic KiTTY
  answered Yes to the changed-key question too, so a changed host key was
  replaced without a word; in KiTTY++ it stores only an unknown key and never
  accepts a changed one (see *Accept new host keys*).

**Removed — ignored if present in an old kitty.ini:**

- `[KiTTY] CtHelperPath` — the Cygwin helper (cthelper) it pointed at was
  never part of this port's build and nothing launched it; the setting and
  the sources went in 0.85.1.8. A Cygwin shell inside KiTTY++ goes through
  the cygtermd local-proxy route described above.
- `[KiTTY] adb`, `capslock`, `maxblinkingtime`, `paste`,
  `PlinkPath`, `KiPP` — read-but-dead in all 0.84.x builds; the features they
  once toggled either no longer exist or no longer consult them (ADB support is
  simply always available).
- `[KiTTY] localcmd`, `localunsecurecmd` — the `__xy` remote metacommand
  dispatcher they gated was removed for security (remote command-injection
  surface, cf. CVE-2024-23749); the switches were a booby trap without it.
- `[ConfigBox] default`, `left`, `top` — dead getters; `left`/`top` are
  superseded by the automatic config-box position memory.
- `[Agent] scrumble` — the classic key shuffle was never functional in any
  KiTTY release (its shuffle table was never built at runtime), so there is
  nothing to restore. `askconfirmation` and `messageonkeyusage` were revived
  with full — and portable — wiring on request (hknet/KiTTY#14); see the
  *Private-key usage confirmation* section.
- `[PuTTY] keys` — the KiTTY→PuTTY registry replication it triggered had no
  remaining caller.
- `[KiTTY] browsedirectory` - retired in 0.85.1.16: a folder store keeps every
  session at its folder path whatever its value. Read and ignored.
- `[KiTTY] psnotify` - retired in 0.85.1.16: program status notices (OSC 7501)
  follow the session's Terminal > Notifications, as OSC 9, 777 and 99 do.
- `putty.ini` - no program reads it any more (0.85.1.16). A putty.ini with a
  `[KiTTY]` section beside kitty.exe and no kitty.ini is copied into kitty.ini once.

**A kitty.ini written by hand** with a section or a setting twice is merged
once at start: classic KiTTY used a setting's last value, Windows' ini
functions (which KiTTY++ now reads through) take the first. The later parts
of a section join the first, a setting keeps one line with its last value,
comments stay, and the file as it was is kept beside it (`kitty.ini.<date>.bak`).

Everything else in `docs/examples/kitty.ini.example` is verified honored.

---

## Credits

KiTTY was developed by **Cyril Dupont** ([cyd01/KiTTY](https://github.com/cyd01/KiTTY/)),
based on **PuTTY** by **Simon Tatham** and contributors. Several features integrate
third-party patches (RuTTY, the covidimus background-image patch, Patrick Cernko's
key-confirmation patch, LePuTTY ZModem, and others), credited in their sections above.
This 0.85-based port preserves those features on a current PuTTY base.
