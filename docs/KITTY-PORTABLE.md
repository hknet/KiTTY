# KiTTY++ Portable (`kitty_portable.exe`)

`kitty_portable.exe` is the portable edition of KiTTY++. It has the same
functions as `kitty.exe` (the SSH, Telnet, Rlogin and Raw client, the KiTTY++
features). It keeps saved sessions and most runtime state in files beside the
executable or in its configuration directory, not in the Windows registry.

## Differences from `kitty.exe`

| | `kitty.exe` (standard) | `kitty_portable.exe` |
|---|---|---|
| Saved sessions | Windows registry (`HKCU\Software\kapper.net\KiTTY`) | files beside the exe or in the configuration directory, one file per session at its folder path (`Sessions\Linux\web\srv01`) |
| SSH host keys / host CAs | Windows registry | `SshHostKeys\` (configurable: `[KiTTY] sshhostkeys`) / `SshHostCAs\` in the portable configuration directory |
| Random seed | `KITTY.RND` in the user profile | `KITTY.RND` in the portable configuration directory (was `PUTTY.RND`: renamed on the first read) |
| Recent sessions, jump list, update check | Windows registry / profile | portable files such as `Jumplist` and `KiTTYState` |
| Window positions (configuration window, Manage Sessions, kageant's key list and agent log, About boxes, ...) | Windows registry (`AuxWinPos`) | `kitty_windowpos.ini` beside the exe |
| Global options (`kitty.ini`) | beside the exe / `%APPDATA%` | beside the exe or in the configuration directory |
| Installation or admin rights | not needed | not needed |
| Roams with the Windows user profile | yes | no: the state moves with the folder |

The code is the same, built with `MOD_PORTABLE`. It defaults to **folder
storage** (`savemode=dir`) and looks for its configuration (`kitty.ini`) in
the executable's folder first. Auto-login passwords in the session files are
protected at rest with a master password (the default) or with Windows DPAPI
(`[KiTTY] PortablePasswordProtection`).

**Session folders are folder paths.** A session's name is its folder path
plus its name, `Linux\web\srv01`, stored as the file `Sessions\Linux\web\srv01`.
Such a session folder can live in Git. The same name can exist in two
folders. Sessions filed by their Folder value only stay reachable by their
bare name. Manage Sessions > Arrange... moves them to their folder path. A
folder's manual order is the file `.kittyorder` in its directory:
[SESSION-FOLDERS.md](SESSION-FOLDERS.md).

**Only session files are listed. Session files can carry a suffix.** The
folder store lists a file only when it holds a `HostName` or `Protocol`
setting, in either file format. Dot-files and dot-folders (`.git`,
`.gitignore`) are never read. A README or a log beside the sessions stays
out of the list.

`[KiTTY] fileextension` (Application > KiTTY++ Settings > Storage & Backup,
"Session File Extension") adds an ending such as `.ktx` to every session file
name. It keeps session files apart from other files in the folder. The list
shows the names without it. It is also the file type registered for
double-clicked session files. Details:

- Old KiTTY's key. A missing leading dot is added. Default: none, `.ktx` in a new store.
- a session file without the suffix is still listed. Its next save adds the
  suffix
- a save to a file name that already belongs to another session is refused
- a changed suffix offers to rename the existing files
- a session named `CON`, `NUL`, `COM1` or another Windows device name, or one
  ending in a dot or a space, can be saved

Layout, name escaping and file format for tools that write session files:
[SESSION-FOLDERS.md](SESSION-FOLDERS.md).

**Host key folder and putty.conf.** Application > KiTTY++ Settings > Storage
& Backup, group "This KiTTY++":

- "Host Keys Folder": folder field with a folder picker
  (`[KiTTY] sshhostkeys`)
- "Host Key File Extension" (`hostkeyextension`, old KiTTY's key as well):
  adds an ending such as `.khk` to host key file names. Default: none, `.khk`
  in a new store without host keys. Apply renames the existing host key
  files at once.

Either ending changed in kitty.ini by hand is offered as a rename at the
next start of the configuration window (Yes / No / Storage & Backup...).
After No, host keys under an old ending are not read. A host key file
without the ending is renamed when its host is first used. Where both names
exist, the file with the ending is read.

The `Sessions`, `sessionsuffix`, `SshHostKeys` and `keysuffix` values of a
putty.conf beside the exe are copied into kitty.ini once (as `sessions`,
`fileextension`, `sshhostkeys` and `hostkeyextension`). From then on
kitty.ini applies. putty.conf stays unchanged and is no longer read. A
putty.conf in the working directory is not read. kitty.exe reports the copy
on the console it was started from, or in a message box. The
`sessionsuffix` / `keysuffix` keys of 0.85.1.13 in kitty.ini are copied the
same way and removed.

**Migration handles nested session folders.** Application > Migration:

- "Make a portable copy...": writes the copy's sessions into folders
- "Take a folder store...": reads every subfolder, plus the store's own
  `sessions` / `sshhostkeys` location and suffixes
- (old) KiTTY Folders: lists only real session files in Sessions. The field
  "Suffix to remove from file names", filled in from the old store's
  putty.conf, shows the names as they will be imported

## Scope and password portability

Portable mode covers the saved sessions and the SSH trust and cache state of
`kitty_portable.exe`: sessions, SSH host keys, SSH host CAs, the random seed,
recent and last-session state, jump-list state, the update-check cache. All
of it lives in the portable configuration directory. Window positions and
sizes are kept in `kitty_windowpos.ini` beside the exe, per monitor layout,
by every program of the suite that runs from the folder. Nothing of it goes
to the registry.

`klink`, `kscp` and `ksftp` from the same folder load those sessions and
check those host keys. Every program sets `KITTYPP_DIR` to its own folder at
each start. A setting written as `%KITTYPP_DIR%\...` keeps working when the
USB stick gets another drive letter. The default log path here is
`%KITTYPP_DIR%\logs\&H\&Y-&M-&D.log`.

**Exception: DPAPI is machine-bound.** A DPAPI-encrypted session password is
protected at rest for the current Windows account. It does not decrypt on
another PC. For passwords that move with the folder, use a **master
password**: Application > KiTTY++ Settings > Storage & Backup, "Passwords in a
folder store", "Passwords protected with: a master password"
(`[KiTTY] PortablePasswordProtection=master`, the default in portable mode).
Copy the files. The master password unlocks them on the other machine.

## Use cases

- **Run from a USB stick or a network share.** Saved sessions and the SSH
  trust cache move with the folder. No installation, no admin rights.
- **Smaller registry footprint.** Sessions, host keys and CAs, the random
  seed, recent state and the update cache are files, not HKCU or profile
  entries.
- **Simple backup and sync.** Back up or sync the folder. No registry export.

## How to set it up

1. Put `kitty_portable.exe` in its own folder (for example on a USB stick).
2. Start it. It stores saved sessions in `Sessions\`, SSH host keys in
   `SshHostKeys\` (or the folder `sshhostkeys` points to), host CAs in
   `SshHostCAs\`, small state and cache files in the portable configuration
   folder.
3. Optional: a `kitty.ini` beside the exe sets options in advance. The
   portable build already defaults to folder storage.
4. Backups: `Backups\kitty-portable-latest` plus time-stamped
   `Backups\kitty-portable-YYYYMMDD-HHMMSS` folders.
   `[KiTTY] portablebackupcount=0` turns the time-stamped backups off.
   Another number sets how many are kept.

> The standard `kitty.exe` uses file storage when a `kitty.ini` with
> `savemode=dir` sits beside it. `kitty_portable.exe` has that as its
> built-in default.

---
*Part of the KiTTY++ port to PuTTY 0.85. Built with the CMake/MinGW
cross-compile flow, optimized for release, stripped. The standard ZIP holds
plain, uncompressed executables. The `-upx.zip` variant and the installers
hold UPX-packed ones.*
