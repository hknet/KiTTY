# KiTTY++ internal commands

KiTTY++'s *send-text* box (keyboard shortcut `input`, default **Ctrl+F8**)
sends the typed line to the remote host. A line starting with `/` is an
**internal command** instead: KiTTY++ executes it locally. **`/help`** in the
box shows a one-line summary of every command. This document is the full
reference. A `/line` that matches no internal command is sent to the host as
ordinary text.

The line under the input field shows the result of the last command:
`Done: /name`, the new state of a setting (`The size in the title: on`), a
written file with its full path
(`Saved: C:\Users\...\Pictures\KiTTY++\screenshot-....png`), the reason a
file was not written (`Not saved: ... (Access is denied)`), or
`Not a command: sent to the host as text`. The line wraps a long path instead
of cutting it. Its text can be selected and copied. A longer result (`/init`)
makes the line and the box grow, up to ten lines. Beyond ten lines it
scrolls. A short result takes it back to two lines.

No command opens a box of its own for its result, because a modal box would
stop the session while it is open. The only exception is `/passwd` (debug
mode). `/delreg` shows its question beside the session, `/savektx` its
Save-As box. The result line shows the outcome once they are answered.

Each entry below shows whether the effect **persists**:

- *runtime only*: lasts until the window is closed.
- *kitty.ini*: a key in `[KiTTY]` (or another section) sets the startup
  default for **all** windows.
- *session*: stored in the saved session (kept with `/save` / `/savenew`).

Related features (send-text boxes, `[Shortcuts]`, save modes):
[FEATURES.md](../FEATURES.md).

## Window & title

### /size

Toggles the `[cols x rows]` size suffix in the window title. With the title
decorations off entirely (see `/wintitle`), `/size` turns on the decorations
and the suffix together, so the size always shows.

**Persists:** runtime only. Startup default: kitty.ini `size=yes` (the key
can only enable the suffix: `size=no` has no effect).

### /wintitle

Toggles the status information in the title bar for this KiTTY++ instance:
the size suffix, the PROTECTED / ONTOP / BROADCAST / RESTRICTED markers and a
program's reported status.

**Persists:** runtime only. kitty.ini `wintitle=no` disables the decorations
at startup (only `no` has an effect: decorations are the default).

### /title `[text]`

Sets the Window-Title of this window only. It is not saved. `/title` with no
text returns to the session's saved Window-Title.

**Persists:** runtime only.

### /transparency

Toggles window transparency. When turned on, the transparency level is the
session's configured value (*Window → Appearance → Background*). A session
with no configured value starts fully opaque. The command acts on the
terminal window. A Direct2D window opened opaque stays opaque: a Direct2D
window that may be transparent is layered from its creation, so a
transparency change applies to the next window.

**Persists:** runtime only. The level is a session setting. kitty.ini
`transparency=yes/no` enables or disables the feature at startup.

### /backgroundimage

Toggles the background-image feature.

**Persists:** runtime only. Startup default: kitty.ini `bgimage=`.

### /hyperlink

Toggles clickable URLs (hyperlink detection) in the terminal.

**Persists:** runtime only. Startup default: kitty.ini `hyperlink=`.

### /winroll

Toggles the roll-up feature: a double-click on the title bar collapses the
window to its title bar and back.

**Persists:** runtime only. Startup default: kitty.ini `winroll=`.

### /redraw

Forces a full repaint of the terminal window.

**Persists:** action, nothing stored.

### /refresh

Re-renders the background image.

**Persists:** action, nothing stored.

## Info

### /init

Shows the configuration environment of this KiTTY++ instance on the result
line, one value per line: configuration directory, save mode, initial
directory, the kitty.ini and backup-file paths, the window class name. It
shows *which* configuration a running KiTTY++ uses.

**Persists:** informational, nothing stored.

### /session

Shows on the result line the saved session this window is bound to (the
session `/save` writes to). For an ad-hoc connection it shows that there is
none.

**Persists:** informational, nothing stored.

### /urlregex

Shows on the result line the regular expression for URL detection (see
`/hyperlink`) and whether it is the built-in default. A custom expression that
does not compile is shown with the engine's reason. Links then use the
built-in default.

**Persists:** informational, nothing stored.

### /help

Shows the compact list of all internal commands (the one-line summaries of
this document, grouped the same way) in a separate resizable window. The
window stays open while commands are typed into the send-text box. `/help`
with the window already open brings it to the front. Esc or Close dismisses
it. The text can be selected and copied (Ctrl+A, Ctrl+C).

**Persists:** informational, nothing stored (the window position is kept
like that of the other pop-up windows).

## Settings & storage

### /save

Saves the window's **live** settings to its saved session: font, colours,
window size, logging, everything the configuration box saves. For a window
not bound to a saved session, the result line points to `/savenew` instead.
The result line also shows the session written, or the reason it was not.

**Persists:** session.

### /savenew `<name>`

Saves the live settings as a **new** session `<name>` and switches this
window's identity to it. Later `/save` calls write there. The title
decorations show the new name. **Save as New Session...** in the window menu
opens Change Settings with the host in the session name field (`user@host`
when a session with the host's name exists). Its **Save** requires a
confirmation before it replaces a session of that name.

**Persists:** session.

### /savektx

Exports the live settings to a `.ktx` connection file, chosen in a Save-As
box beside the session. The session keeps running while the box is open.
Only one such box opens at a time. A `.ktx` file double-clicked or passed on
the command line opens that connection directly. Once the box is closed, the
result line shows the file written, or the reason it was not.

**Persists:** the exported file.

### /savemode

Cycles the configuration save mode: **registry → file → dir → registry…**.
The mode applies immediately to this instance. "file" is also written to
kitty.ini (`savemode=file`), so it survives a restart. Registry and dir modes
remove the `savemode=` key. The result line shows the new mode and whether
kitty.ini now holds it. When kitty.ini could not be written, the mode applies
to this window only and the line shows the reason.

**Persists:** kitty.ini for "file". Runtime only for the others.

### /savereg

Exports the complete KiTTY++ registry configuration (sessions, host keys,
settings) immediately and waits for the export. It runs whether or not
anything changed since the last backup. The file is a timestamped `kittynew-YYYYMMDD-HHMMSS.sav`
beside `kitty.ini` in `%APPDATA%\KiTTY`, or at the `[KiTTY] sav=` path if one
is set. The oldest files are pruned to `[KiTTY] savbackupcount`. A portable
copy writes a dated copy of its folder store to `Backups\kitty-portable-...`
instead (`portablebackupcount`). The result line shows the file or folder
written, or that backups are switched off (a count of 0).

**Persists:** the exported file.

### /loadreg

Imports the newest backup (see `/savereg`) into the registry: the backup that
start-up would restore from. Only a backup of the hive in use counts. A copy
with `KiClassName=PuTTY` skips the backups of the default hive. A copy with
the default hive skips the backups of PuTTY's hive. Backups written by older
KiTTY versions are recognised and read as well. The result line shows the
file loaded, or that there was none. In a folder store (savemode=dir)
`/loadreg` is refused. A folder store backup in `Backups` is restored by
hand: close every KiTTY++ program, copy the backup back into the folder.

**Persists:** registry.

### /delreg

**Deletes the whole KiTTY++ registry tree**: all saved sessions, host keys
and settings stored in the registry. Before the delete, a Yes/No question shows the key and defaults to No. The question does not hold up the session. Closing the
question, or the command box, counts as No. Configurations saved in file or
dir mode are not touched. In a folder store (savemode=dir) `/delreg` is
refused before the question. Use with care. Run `/savereg` first for a backup.
The result line shows the key deleted, or the reason it is still there.

**Persists:** destructive registry action.

### /savesessions

Exports only the saved sessions (not host keys or global settings) to
`kitty.ses` beside the `/savereg` backups (`%APPDATA%\KiTTY` for an installed
copy). The result line shows the file with its full path.

**Persists:** the exported file.

### /copytoputty

Copies KiTTY++'s saved sessions and SSH host keys into stock PuTTY's registry
location (`Software\SimonTatham\PuTTY`). **PuTTY's existing sessions are
replaced**, but only by a complete copy: the sessions are copied aside first.
When that fails, PuTTY's own sessions stay as they were. KiTTY++-specific
settings are stripped from the copies. The result line shows how many
sessions were copied, or the reason none were. Nothing at all is copied when
this copy already uses PuTTY's hive (`KiClassName=PuTTY`) or a folder store
(savemode=dir).

**Persists:** registry (PuTTY's).

### /switchcrypt

Removed. Encrypted configuration files are no longer written. The command
only shows that on the result line. Existing encrypted `.ktx` files are still
read.

**Persists:** nothing.

### /delfolder `<name>`

Drops `<name>` from this window's folder list in memory. Nothing is saved
(`[KiTTY] Folders` is unchanged) and no session is moved or deleted. The list
is read again from the store the next time it is loaded (configuration box,
Manage Sessions). A folder that holds sessions is listed from them anyway.
To delete a folder, use Del folder in the session list or in Manage Sessions.

**Persists:** nothing.

### /loadinitscript `[file]`

Loads or reloads the login-script file for this session. With `[file]`, it
loads that file. Without, it reloads the session's configured script
(*Connection → Login → Login script*). The script content is stored in the
session settings. When the session also has a rutty script
(*Session → Scripting*), the result line points that out: while that script
runs, both scripts watch the output and send.

**Persists:** session (after `/save`).

## All KiTTY++ windows

### /command `<text>`

Sends `<text>` to **all** open KiTTY++ windows at once, as if it were typed in
each window's send-text box. `<text>` can therefore be an internal command
(e.g. `/command /size`) or text for every remote host.

**Persists:** action, nothing stored.

### /sizeall

Resizes all open KiTTY++ windows to this window's configured size.

**Persists:** runtime only.

## Behaviour & diagnostics

### /shortcuts

Reloads the `[Shortcuts]` key bindings from kitty.ini after an edit of the
file. No restart is needed. The `[Shortcuts]` syntax is in FEATURES.md.

**Persists:** kitty.ini is the source.

### /noshortcuts

Disables the keyboard-shortcut layer (all `[Shortcuts]` bindings) until this
instance restarts or `/shortcuts` re-enables it.

**Persists:** runtime only. kitty.ini `shortcuts=no` disables it at startup.

### /nomouseshortcuts

Disables the mouse-shortcut layer until this instance restarts.

**Persists:** runtime only. kitty.ini `mouseshortcuts=no` disables it at
startup.

### /bcdelay `[ms]`

Sets the between-character send delay to `ms` milliseconds (no argument:
3 ms, `0`: off). The delay paces every automatic keyboard send
(autocommand, login scripts, send-text boxes), for hosts that drop characters
arriving too fast.

**Persists:** runtime only. Startup default: kitty.ini `bcdelay=`.

### /PrintCharSize `<n>`

Sets the font size for printing (*File → Print* / print controls).

**Persists:** runtime only. Startup default: kitty.ini `[Print] height=`.

### /PrintMaxLinePerPage `<n>`

Sets the maximum number of lines per printed page.

**Persists:** runtime only. Startup default: kitty.ini `[Print] maxline=`.

### /PrintMaxCharPerLine `<n>`

Sets the maximum number of characters per printed line.

**Persists:** runtime only. Startup default: kitty.ini `[Print] maxchar=`.

### /zmodem

Toggles the ZModem file-transfer feature (the `rz`/`sz` integration).

**Persists:** runtime only. Startup default: kitty.ini `zmodem=`.

### /fileassoc

Registers the session file extension for the current user, so a
double-click on such a file opens it with this kitty.exe. The extension is
the one set in kitty.ini (`fileextension`, shown at Application > KiTTY++
Settings > Storage & Backup as "Session file extension"), `.ktx` when none is
set. `/help` shows the extension in force. An extension owned by another
program is left alone and listed in the report.

**Persists:** registry (per-user file association).

### /initlauncher

Makes the running launchers rebuild their menus, as their Refresh does.
Nothing is written.

**Persists:** nothing.

### /debug

Toggles debug mode. Debug mode enables extra diagnostics (and `/passwd`).

**Persists:** runtime only. Startup default: kitty.ini `debug=`.

### /passwd

**Debug mode only** (see `/debug`). Without debug mode the line is sent to
the host as plain text. Shows the session's stored password in a message box
**and copies it to the clipboard**. The clipboard keeps the password until it
is overwritten.

**Persists:** informational, nothing stored.

### /screenshot

Saves a screenshot of the terminal window as
`screenshot-<YYYYMMDD>-<HHMMSS>.png`. An installed KiTTY++ writes to the
user's `Pictures\KiTTY++` (created when missing). A portable KiTTY++ writes
next to its exe. The result line shows the file with its full path, or the
reason it was not written. Without a Pictures folder an installed KiTTY++
writes no file. The image is written with the Windows Imaging Component: on
XP only with the Microsoft .NET Framework 3.0 installed.

**Persists:** the image file.
