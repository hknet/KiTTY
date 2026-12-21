# KiTTY++ MSI installers

Two MSI installers are produced from this directory. Both embed the packaged
binaries of a release directory: kitty.exe with the k* command-line tools. The
portable and `_nocompress` variants are not installed. The portable build is
the no-install form.

| File | Scope | Location | Admin / UAC |
|------|-------|----------|-------------|
| `kitty-system.wxs` → `KiTTY-…-x64-system.msi`  | per-machine (all users) | `C:\Program Files\KiTTY` | **Yes** (elevation required) |
| `kitty-peruser.wxs` → `KiTTY-…-x64-peruser.msi` | per-user (current user)  | `%LOCALAPPDATA%\Programs\KiTTY` | **No** (no UAC) |

Both add Start-Menu shortcuts and an Add/Remove-Programs entry, and
remove everything cleanly on uninstall. They use **distinct UpgradeCodes**, so
they are independent products and can even coexist.

The Start menu folder is `KiTTY++` (`KiTTY` up to 0.85.1.18). A major upgrade
removes the old product first. Its folder goes with it.

The Desktop shortcut is opt-in: `msiexec /i <msi> DESKTOPSHORTCUT=1`. An
upgrade keeps it if the Desktop still has the one an earlier package wrote
(`KiTTY.lnk` up to 0.85.1.17, `KiTTY++.lnk` since).

Since 0.85.1.25, both on by default, each install and upgrade following its
own command line:

- `.ppk` file type: open = kageant loads the key file, edit = kittygen.
  `PPKASSOC=0`: not registered. A choice in Windows' "Open with" stays in
  force.
- The install folder on the PATH: the machine PATH (system MSI), the user's
  PATH (per-user MSI). `ADDTOPATH=0`: PATH unchanged.

Uninstall removes both.

The launcher's autostart (the Startup shortcut "KiTTY++ Launcher") is written
by a fresh install; an upgrade writes it only if the Startup folder still has
it, so an autostart that was turned off stays off.

## Building

WiX 5 (`dotnet tool install --global wix --version 5.0.2`), once for each
scope (`system`, `peruser`). `<rel>` holds the packaged binaries. `windows`
is this repository's `windows\` directory, for the shortcut icons.

```powershell
wix build -arch x64 -ext WixToolset.Util.wixext -bindpath <rel> -bindpath windows `
  -o <rel>\KiTTY-<version>-x64-<scope>.msi windows\installer\kitty-<scope>.wxs
```

## Upgrades: what happens to running KiTTY++ windows

An in-place upgrade has to replace `kitty.exe` while sessions may be open, so
both packages take part in the **Restart Manager (RM)** protocol. Every KiTTY++
window registers itself with `RegisterApplicationRestart` — terminals register
their own `-load "SESSION"`, so RM reopens *the session*, not a dead command
line. Config-box-spawned children (launched internally as `putty &<handle>`)
register the resolved `-load "SESSION"` too, so their expired file-mapping
handle is never replayed.

| Install mode | Files-in-Use prompt | Running windows |
|---|---|---|
| Full UI (`msiexec /i`, and the in-app updater) | yes, defaulting to *"close and restart"* | closed by RM, then reopened and reconnected |
| Silent (`/qn`) — user or winget | none; Windows always uses RM at silent UI level | closed by RM, then reopened and reconnected |
| Silent, **SYSTEM-initiated** (SCCM, Intune, a SYSTEM scheduled task) | none | closed by RM, then reopened — but into no desktop |

The package used to try to suppress the restart for that last case by setting
`MSIDISABLERMRESTART=1` when `UserSID` was `S-1-5-18`. **That was removed in
2026-08 because it never worked:** the property only has an effect if it is set
*before* the Restart Manager session opens, and the action was sequenced well
after it. It is not a loss in practice — in a SYSTEM context there is no desktop
for the relaunched windows to appear on.

**Deploying in SYSTEM context? Pass the property yourself** — on the command
line it is set early enough and demonstrably works:

```
msiexec /i KiTTY-<ver>-x64-system.msi /qn MSIDISABLERMRESTART=1   # never reopen
```

Two consequences worth knowing:

- **kageant is restarted empty.** It registers a bare relaunch, so the agent
  comes back with no keys loaded and passphrases must be entered again. Its
  `loadonstartup` / `startupkeyN` settings reduce this.
- **The `util:CloseApplication` steps are a fallback, not the main path.** They
  are sequenced at 3999, well after `InstallValidate` (1400) where RM does its
  work, so on a healthy upgrade RM has already closed everything and they find
  nothing to terminate. They exist to keep the upgrade itself unblockable.

## GUIDs are fixed on purpose

The `UpgradeCode` and `Component` GUIDs in the `.wxs` files are **hard-coded and
committed deliberately**. They are **not secrets** — every shipped MSI exposes
them (`msiinfo` / Orca) — but they **must stay stable across releases** so
Windows recognises upgrades of a prior install. **Do not regenerate them.**

- per-machine UpgradeCode: `69EA2DD5-EF19-4811-B324-EF34CAA6942C`
- per-user UpgradeCode:    `578952A6-AA7F-4146-918B-47803234700B`
