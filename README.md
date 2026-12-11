# KiTTY++ (PuTTY 0.85 port)

**KiTTY++** is a feature-rich fork of [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/),
the free Windows SSH/Telnet client. This branch is a **forward-port of the old KiTTY features and more
onto current PuTTY 0.85**: many extras on top of a modern, security-patched
PuTTY core (≈1,300 upstream commits newer than KiTTY's original 0.76b base).

> **Beta release** (`0.85.1.23-beta`). The full KiTTY++ feature set on a modern, security-patched PuTTY 0.85 core, including a post-quantum key-exchange warning and a console CLI key generator (`kittygen-cli.exe`). Read the known issues below as well.

## Screenshots

*(click an image to enlarge)*

A terminal session with a clickable, underlined hyperlink:

<a href="screenshots/terminal.png"><img src="screenshots/terminal.png" width="641" height="151" alt="KiTTY++ terminal with a clickable, underlined URL"></a>

The configuration of the GPU-Renderer, in the light and the dark theme:

<p>
<a href="screenshots/renderer_light.png"><img src="screenshots/renderer_light.png" width="49%" alt="KiTTY++ GPU-Renderer settings, light theme"></a>
<a href="screenshots/renderer_dark.png"><img src="screenshots/renderer_dark.png" width="49%" alt="KiTTY++ GPU-Renderer settings, dark theme"></a>
</p>

The OSC 7501 status sub-window, in-terminal search:

<img width="49%" alt="OSC 7501 Status Window view" src="https://github.com/user-attachments/assets/6214b59f-a8f8-43c8-b965-19b9ef2a67bc" />
<img width="49%" alt="in-Terminal Search view" src="https://github.com/user-attachments/assets/8d1a91bc-9806-43f4-89fc-f5d0d8df5d68" />


The script [`docs/examples/kittypp-demo.sh`](docs/examples/kittypp-demo.sh) generated the screenshot content.

---

## Download

The latest build is on the **[Releases page →](https://github.com/hknet/KiTTY/releases/latest)**.

Current release: **[KiTTY++ 0.85.1.23-beta](https://github.com/hknet/KiTTY/releases/tag/kitty-0.85.1.23-beta)**

| Download | Use it when |
|---|---|
| **[Installer: per-user (no admin)](https://github.com/hknet/KiTTY/releases/download/kitty-0.85.1.23-beta/KiTTY-0.85.1.23-beta-x64-peruser.msi)** | **Recommended.** Installs for the current user only, **no UAC prompt** (`%LOCALAPPDATA%\Programs\KiTTY`). |
| **[Installer: system-wide](https://github.com/hknet/KiTTY/releases/download/kitty-0.85.1.23-beta/KiTTY-0.85.1.23-beta-x64-system.msi)** | All users, into `Program Files` (requires admin). |
| **[Portable ZIP](https://github.com/hknet/KiTTY/releases/download/kitty-0.85.1.23-beta/kitty-0.85.1.23-beta.zip)** | No install: run from a folder or USB stick. Includes `kitty_portable.exe` and all command-line tools. Executables are **not** UPX-packed (antivirus-friendly). |
| **[Portable ZIP (UPX)](https://github.com/hknet/KiTTY/releases/download/kitty-0.85.1.23-beta/kitty-0.85.1.23-beta-upx.zip)** | Same contents with `kitty.exe`/`kitty_portable.exe` UPX-packed for the smallest download. Some antivirus engines flag UPX. If in doubt, take the standard ZIP. |
| **[Portable ZIP: 32-bit](https://github.com/hknet/KiTTY/releases/download/kitty-0.85.1.23-beta/kitty-0.85.1.23-beta-32bit.zip)** | The same suite built for 32-bit Windows, for systems a 64-bit binary cannot run on. |
| **[ISO image](https://github.com/hknet/KiTTY/releases/download/kitty-0.85.1.23-beta/kitty-0.85.1.23-beta.iso)** | Both builds (64-bit and 32-bit) as plain files on one ISO. Mount it into a virtual machine: no network or install needed. |

Both installers add Start-Menu shortcuts and an Add/Remove-Programs entry. Both uninstall
cleanly. The Desktop shortcut is added only on request:
`msiexec /i KiTTY-<version>-x64-system.msi DESKTOPSHORTCUT=1` (the same for the per-user MSI).
An upgrade keeps the shortcut an earlier version installed. Every download is checksummed (`SHA256SUMS` in the ZIP). All executables are
Authenticode-signed.

### Windows versions

The floor is Windows XP. The 32-bit ZIP runs there: every program of the suite, plus SSH and
Telnet sessions, verified by an automated run on an XP SP3 virtual machine. Every
API the suite needs beyond XP is loaded dynamically with a fallback instead of being
imported. An old system therefore starts the programs instead of failing in the loader.
Pictures other than BMP (a JPEG or PNG background image, far2l's images, the `/screenshot`
command) use the Windows Imaging Component, which Vista and later have built in. On XP,
install the Microsoft .NET Framework 3.0 (or the WIC redistributable) to get them as on
later Windows.
The 64-bit builds need a 64-bit Windows from Vista / Server 2008 on. Day-to-day testing and
the QA gate run on Windows 10 and Windows 11. Versions in between should run but are not
verified. Reports are welcome.

---

## What's included (KiTTY++ features on PuTTY 0.85)

~46 old KiTTY features are ported and verified, including:

- **Window:** transparency, maximize / fullscreen / saved position on start, always-on-top, roll-up,
  send-to-tray (auto + on-minimize), per-session icons, background image.
- **Hyperlinks:** clickable URLs in the terminal (Ctrl+click configurable) and clickable **OSC 8
  hyperlinks**, underlined Always, On hover or Never. Hovering an OSC 8 link shows its target.
  **Look-alike links are caught** before they open.
- **Sessions & automation:** auto-command after login, auto-password, anti-idle keepalive,
  port-knocking, duplicate-session, immediate-quit, session export/import, scripting (rutty)
  and an in-terminal command console (Ctrl+F8, type `/help`, see [`docs/COMMANDS.md`](docs/COMMANDS.md)).
- **Proxies & jump hosts:** reusable **named proxy** definitions (including SSH jump hosts),
  selectable per session.
- **Security:** saved passwords encrypted at rest (Windows **DPAPI** in registry mode, a
  **master password** for the portable store by default (the protection travels between machines), a **post-quantum
  key-exchange warning** and a built-in **update checker** that verifies the download's
  Authenticode signature chain.
- **SSH agent (kageant):** per-key or global use-confirmation, key-use notifications, a
  remembered startup-key list, a Windows-OpenSSH-agent bridge, `kitty.ini` configuration and
  registry-free autostart for portable installs.
- **Transfers / backends:** ZModem send/receive, WinSCP, FileZilla, kitten-in-terminal-filetransfer & **kscp/ksftp** file transfer with
  **directory-aware uploads/downloads** (OSC 7, see the callout below), **adb** (Android) backend.
- **Terminal:** font resize, protect, print, negative/B&W colours, clear/restart log, far2l extensions.
- **Demo script:** copy [`docs/examples/kittypp-demo.sh`](docs/examples/kittypp-demo.sh) to an SSH server and run `bash kittypp-demo.sh` in a KiTTY++ window. It walks through the display and notification features one step at a time (underline styles, inline pictures and animation, the program status in the title bar, the notice and the overlay). At each step it shows the expected result.
- **Storage:** registry **or** portable file/dir storage (`kitty_portable.exe`), `kitty.ini` configuration
  and a **portable copy** made from the configuration window (Migration > KiTTY++ Storage). A folder
  store can also be taken back into the registry.
- **KiTTY++ Settings:** every setting of the program itself has a panel (Application > KiTTY++ Settings),
  saved on each change. A **System** leaf registers the `ssh://` / `telnet://` /
  `kitty://` links and `.ktx` files with Windows.
- Plus the standard PuTTY tools, renamed KiTTY-style: `klink`, `kscp`, `ksftp`, `kageant`, `kittygen`.
- `kittygen-cli.exe`: a console-mode CLI key generator (generate, convert, fingerprint) for scripts and pipelines. `kittygen-cli --help` lists the options.
- **Quick-Connect or Last-Session Mode:** "loadlastsession=yes/no" selects between loading the last session at once and placing the cursor in the host name field for a quick connection. Also set in Application > Config Window > Session Panel.
- **Folder navigation by mouse or keyboard:** with "foldernavigation=yes" the folders are clicked through in the Session list. With "foldernavigation=no", Ctrl+F and Ctrl+G locate sessions.
- **No modal message boxes:** KiTTY++ can show notices in the terminal window instead of message boxes. With "modalerrors=no" a message for another terminal no longer blocks work. kitty.ini has more modal settings. They are recommended for work without message boxes.
- **Workplace Proxy Mode:** sets one proxy for all connections at a workplace. With named proxies configured, activate one from the launcher or with the workplace proxy in the KiTTY++ configuration window (Connection > Proxy).
- **Dark Mode:** one setting draws every window in the suite: `[KiTTY] theme=system` (the default, follows Windows), `light` or `dark`, also in kageant under *Settings… → Agent*. Needs Windows 10 1809 or newer. See [`FEATURES.md`](FEATURES.md#dark-mode), limits in [`KNOWN-ISSUES.md`](KNOWN-ISSUES.md). Also set in Application > KiTTY++ Settings > Appearance.

> **Hundreds of sessions, in folders of any depth.** **Manage Sessions** (the
> *Manage...* button, or `kitty.exe -manage` on its own) shows the folder tree beside the
> folder's sessions. Drag sessions and whole folders to their place, start several at once,
> copy, clone, rename or delete them from a right click. *Edit* opens one in the
> configuration window. The window reopens at its last position. Folders are real paths
> (`Production\Web\web01`), in the registry and in the portable folder store alike. A
> session folder can live in Git. See [`FEATURES.md`](FEATURES.md#sessions-filter-folders).
>
> <img width="49%" alt="Manage Sessions Window" src="https://github.com/user-attachments/assets/4cb9c90d-580f-4f98-9558-786cc9d294ac" />


> **Uploads land in the shell's `cwd`.** With **OSC 7 directory tracking** on,
> drag-and-drop uploads, *Start WinSCP* and *Start FileZilla* use the shell's **current remote
> directory** instead of `$HOME`. This is the safe, **data-only**
> rework of the old KiTTY's "send file to the current directory" feature. That feature was retired
> because its mechanism was a remote-code-execution hole
> (**CVE-2024-23749**). The new one only *reads* a strictly validated path and
> never runs anything the remote sends. A few lines in the shell startup file enable it:
> **[shell integration how-to →](docs/OSC-INTEGRATION.md)**.

Most KiTTY++ extras read from a `kitty.ini` (`[KiTTY]` section). The release includes an inert `kitty.ini.example` with every supported key commented out. Copy or rename it to `kitty.ini` only for an active config file. For example, URL hyperlinks are enabled with:

```ini
[KiTTY]
hyperlink=yes
```

**[`docs/KITTY-INI.md`](docs/KITTY-INI.md)** explains the settings file: how KiTTY++ finds it, the `savemode`/portable rules and all its sections. It links the fully annotated [`kitty.ini.example`](docs/examples/kitty.ini.example). **[`FEATURES.md`](FEATURES.md)** is the full feature reference, including how to enable each feature. **[`CHANGELOG.md`](CHANGELOG.md)** lists the changes in each release. For SSH certificates instead of per-server `authorized_keys` entries, **[`docs/SSH-CERTIFICATES.md`](docs/SSH-CERTIFICATES.md)** covers the KiTTY++ side and the OpenSSH server side end to end. For logins with a FIDO security key (a YubiKey, for example), **[`docs/FIDO-KEYS.md`](docs/FIDO-KEYS.md)** covers creating the key, the server side and kageant. **[`docs/SSH-SECURITY.md`](docs/SSH-SECURITY.md)** explains what each SSH security setting does and does not do. It also shows the strictest configuration with its cost and the differences from OpenSSH. **[`docs/MLDSA.md`](docs/MLDSA.md)** is for auditors: it maps the ML-DSA standard (FIPS 204) to KiTTY++'s code and its tests. **[`docs/WINDOWS-EVENT-LOG.md`](docs/WINDOWS-EVENT-LOG.md)** covers the Windows Event Log records: the logs, read access and forwarding. **[`docs/AGENTIC-USE.md`](docs/AGENTIC-USE.md)** is for the human in control: how to hand work to an AI agent and keep the SSH keys in human hands. **[`docs/AGENTS-GUIDE.md`](docs/AGENTS-GUIDE.md)** is the AI agent's page: klink, kscp and ksftp with the keys in kageant. **[`docs/SCRIPTING.md`](docs/SCRIPTING.md)** covers script files and the script bridge, with examples in PowerShell and AutoHotkey v2.

---

## Known issues

This is a **beta**. Virtually all old KiTTY features are restored and verified. A few have limitations
or still need real-world testing. The full per-release list is in
**[`KNOWN-ISSUES.md`](KNOWN-ISSUES.md)**. Current highlights:

- **Antivirus / SmartScreen & UPX:** the standard ZIP ships only plain, uncompressed signed
  executables. The `-upx.zip` flavour and the installers carry UPX-packed
  `kitty.exe`/`kitty_portable.exe` (smallest download), which can trip heuristic AV. If
  flagged, use the standard ZIP.
- **far2l shared clipboard, pictures:** both directions are verified over the wire (a
  remote writing the Windows clipboard and reading it, including an 80 KB payload). far2l's
  vertical-block mark survives the round trip through the Windows clipboard. Formatted
  text copied in Windows arrives in far2l as plain text. A picture on the Windows clipboard
  pastes nothing in far2l's editor, which takes text only. A picture round trip through
  far2l is untested.
- **far2l clipboard "Ask" mode** (Window → Copy & Paste): **Allow** opens the clipboard for
  that far2l run. **Always allow this far2l** opens it without the prompt in that session
  (`Far2lClientIds`). "Forget always-allowed far2l clients" clears the list. far2l reads the clipboard only within
  5 seconds of a paste sent from this window. Choose **Deny** if a remote `far2l` must not
  reach the Windows clipboard.
- **adb backend:** verified against test fixtures, not yet against a real Android device.
- **Stored passwords:** saving passwords is optional. Saved ones are encrypted at rest:
  Windows **DPAPI** in registry mode (bound to the user account and machine), an opt-in **master
  password** in portable mode (travels between machines). The master password is never stored. A forgotten
  master password makes the passwords it protected unrecoverable. Neither method defends against malware already
  running as the same user. For the strongest security, prefer SSH keys (kageant).
- **Background image:** the thin margin outside the terminal cell grid is still solid-filled (cosmetic).

To report another problem, **[open an issue](https://github.com/hknet/KiTTY/issues)**.

---

## Building from source

Cross-compiled to Win64 with MinGW + CMake (Ninja) under WSL/Linux:

```bash
cmake -B build-mingw -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw.cmake
cmake --build build-mingw                 # whole tree
cmake --build build-mingw --target kitty  # just kitty.exe
```

The MSI installers are built from [`windows/installer/`](windows/installer/) with WiX v5.
**[`PORTING.md`](PORTING.md)** describes how this fork is structured and ported: the architecture, the `MOD_*` /
parallel-target approach and the constraints to know before editing shared files.

---

## Related Projects

To have a project related to KiTTY++ linked here, notify the repo:

- **QuickPutty** (https://github.com/wiesl/QuickPutty) by friend of this repo [@wiesl](https://github.com/wiesl)
- **Kitty-Session-Manager** (https://github.com/evgeny-test/Kitty-Session-Manager) was updated for this release by [@evgeny-test](https://github.com/evgeny-test)

---

## Credits & licence

- **PuTTY** © [Simon Tatham](https://github.com/sgtatham) and the PuTTY team: the upstream
  this is built on ([putty homepage](https://www.chiark.greenend.org.uk/~sgtatham/putty/)).
- **KiTTY** © Cyril Dupont (9bis): the feature fork this port carries forward (https://www.9bis.net/kitty/).
- **far2l terminal extensions** (the far2l shared clipboard): derived from the
  [**putty4far2l**](https://github.com/ivanshatsky/putty4far2l) project. far2l's PuTTY
  extensions originally by **Ivan Sorokin**, putty4far2l by **unxed**, the 0.78.5 port by
  **Ivan Shatsky**. The [far2l](https://github.com/elfmz/far2l) file manager by **elfmz** and contributors.
- **RuTTY** © 2013-2014 Ernst Dijk: the scripting patch behind *Session → Scripting*
  (`kitty/kitty_rutty.c`).
- This port keeps PuTTY's **MIT licence**: see [`LICENSE`](LICENSE). [`NOTICE`](NOTICE) holds the credits and the one part under its own terms.

The original PuTTY source README is preserved as [`README`](README).
