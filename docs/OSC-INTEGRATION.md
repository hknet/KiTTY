# OSC integration: host requirements

KiTTY++ understands a number of OSC escape sequences sent by programs on the
host. Some work as soon as a program sends them. Others need a line in the
shell's startup file on the host. This page lists, for each sequence, the
KiTTY++ setting and the host requirement.

## Overview

| Feature | Sequence | KiTTY++ setting | On the host |
|---|---|---|---|
| Current directory for uploads | OSC 7 | **Connection > File-Transfer-Settings > Track remote directory (OSC 7 shell integration)**, off by default | The [shell snippet](#shell-integration-bash-zsh-fish-ksh-tcsh) |
| Prompt marks | OSC 133 | **Terminal > Shell Integration > Mark failed commands (OSC 133)**, on. The jump and select keys are actions on **Application > KiTTY++ Settings > Keys & Mouse > Shortcuts** | The [shell snippet](#shell-integration-bash-zsh-fish-ksh-tcsh) |
| Contexts: failed commands, root, switched user | OSC 3008 | **Terminal > Notifications > Notice for failed commands (OSC 3008)**, off by default. **Terminal > Shell Integration > Red frame while the host reports root (OSC 3008)** and **Tinted background as root or as a switched user (OSC 3008)**, on by default | systemd 257 or later: `run0`, `systemd-nspawn`, `systemd-vmspawn` ([below](#contexts-osc-3008)) |
| Program status | OSC 7501 | **Terminal > Notifications** and the **Title bar & Notifications** group of **Application > KiTTY++ Settings > Terminal** | A program that reports its status ([below](#program-status-osc-7501)) |
| Desktop notifications | OSC 9, 777, 99 | **Terminal > Notifications > Desktop notifications (OSC 9, 777, 99, 7501, 3008)** | A program that sends them: `printf`, `kitten notify` |
| Taskbar progress | OSC 9;4 | **Terminal > Notifications > Progress and status on the taskbar button** | A program that sends it |
| Hyperlinks | OSC 8 | **Window > Hyperlinks > Allow OSC 8 hyperlinks**, on | Programs that write them: `ls --hyperlink=auto`, Rich/Textual applications |
| Remote clipboard | OSC 52 | **Window > Copy & Paste > Remote clipboard** | Neovim 0.10 and later has it built in. Vim needs a plugin (vim-oscyank) |
| Clipboard with types, paste events | OSC 5522 | the same as OSC 52 | `kitten clipboard` |
| File transfer through the terminal | OSC 5113 | **Connection > File-Transfer-Settings**, **Application > KiTTY++ Settings > Transfers & Tools > OSC 5113 (kitten)** | `kitten transfer` |
| Inline images, kitty graphics | APC `_G` | **Terminal > Image Protocols > Show inline images (kitty graphics protocol)**, on | Nothing. Programs: `kitten icat`, `chafa -f kitty`, `timg -pk`, pi ([below](#inline-images)) |
| Inline images, iTerm2 | OSC 1337 `File=` | **Terminal > Image Protocols > Show inline images (iTerm2 OSC 1337)**, on | Nothing. Programs: `imgcat`, `chafa -f iterm`, `timg -pi` |
| Inline images, Sixel | DCS `q` | **Terminal > Image Protocols > Show inline images (Sixel)**, on | Nothing. Programs: `chafa -f sixels`, `timg` (finds it through `CSI c`, [below](#inline-images)), img2sixel, lsix |
| True colour and terminal name | `COLORTERM`, `TERM_PROGRAM` (environment, not OSC) | **Application > KiTTY++ Settings > Terminal > Send COLORTERM and TERM_PROGRAM to the server**, on | SSH: `AcceptEnv COLORTERM TERM_PROGRAM` in `sshd_config` ([below](#colorterm-and-term_program)) |
| What the session reports | `CSI c`, `CSI > q`, `DCS + q`, OSC 1337 `Capabilities`, `CSI ? Ps $ p` | **Terminal > Features > Report as a VT220 with this session's features (CSI c)**, on. The other answers follow the session's switches | Nothing ([below](#what-kitty-reports-about-itself)) |
| Keys, cursor shape, colour, focus, synchronized output | CSI, DCS, OSC 4/10/11/12 | per feature ([below](#understood-without-anything-on-the-host)) | Nothing |

Details of each feature: [FEATURES.md](../FEATURES.md). Inside tmux, GNU
screen, zellij or dtach, most of these need more setup:
[tmux, screen, zellij and dtach](#tmux-screen-zellij-and-dtach).

## COLORTERM and TERM_PROGRAM

Each new SSH or Telnet connection sends `COLORTERM=truecolor` and
`TERM_PROGRAM=KiTTY++`. Programs read `COLORTERM` to decide on 24-bit
colour. `COLORTERM` is left out while the session's ANSI colour or 24-bit
colour (**Window > Appearance > Colours**) is off. A session's own value
(**Connection > Login > Environment**) takes precedence. An empty value there
means the variable is not sent.

An SSH server accepts only the variables listed in `sshd_config`. It drops
the rest **silently**: the session opens without the variables.
On the host, as root:

```
# /etc/ssh/sshd_config (or a file in /etc/ssh/sshd_config.d/)
AcceptEnv COLORTERM TERM_PROGRAM
```

A file in `/etc/ssh/sshd_config.d/` needs the `.conf` ending
(`accept-env.conf`). Debian and Ubuntu include only `*.conf` there. Their own
`sshd_config` already accepts `COLORTERM`, so a file without the ending shows
as `TERM_PROGRAM` alone missing. `sshd -T | grep -i acceptenv` shows the
settings sshd reads. Then reload sshd (`systemctl reload ssh` or `sshd`).
Check from a new session: `env | grep -E 'COLORTERM|TERM_PROGRAM'`. The
Terminal Window's Event Log lists each variable the server refused. Without
access to `sshd_config`, set `COLORTERM=truecolor` in the shell's startup
file instead.

## What KiTTY++ reports about itself

A program on the host can query the terminal for its capabilities. KiTTY++
builds every answer from this session's settings at the time of the query.
The answers are therefore correct over SSH, whatever `TERM` is set to:

| Question | Answer |
|---|---|
| Device attributes, DA1 (`CSI c`) | A VT220, `ESC [ ? 62 ; ... c`, with only the attributes the session has: 1 (132 columns, not with remote resizing disabled), 2 (a printer is set), 4 (Sixel), 22 (ANSI colour), 52 (the remote clipboard may be written). **Terminal > Features > Report as a VT220 with this session's features (CSI c)** (`ReportVT220`, the first box on the panel, on by default). Off: the old VT102 answer `ESC [ ? 6 c`. An answer a program set with DECSCL 50 takes precedence. |
| Terminal name, XTVERSION (`CSI > q`) | `DCS > \| KiTTY++ <version> ST` |
| Terminfo capabilities, XTGETTCAP (`DCS + q <hex names> ST`) | One reply per name, `DCS 1 + r` with the value or `DCS 0 + r` for a name not answered. `TN` (the session's terminal type), `Co` / `colors`, true colour `RGB` / `Tc` / `setrgbf` / `setrgbb`, `Ms` (only while the remote clipboard may be written), `Sync` (only with a hold limit above 0), cursor shape `Ss` / `Se`, bracketed paste `BE` / `BD` / `PS` / `PE`, focus reports `fe` / `fd` / `kxIN` / `kxOUT` (only with focus reporting allowed). |
| Feature tags, iTerm2's `OSC 1337 ; Capabilities` | `OSC 1337 ; Capabilities=<tags>`: true colour, clipboard, mouse, cursor shapes, UTF-8, title, bracketed paste, focus, strikethrough, synchronized output, hyperlinks, notifications, Sixel, inline images, progress, each only while its switch is on. |
| Cell size, iTerm2's `OSC 1337 ; ReportCellSize` | `OSC 1337 ; ReportCellSize=<height>;<width>;<scale>`: the cell in points (1/96 inch on Windows) and the pixels per point (DPI / 96), whatever the switches (a query like `CSI 16 t`). |
| Modes, DECRQM (`CSI ? Ps $ p`, `CSI Ps $ p`) | Every mode KiTTY++ implements: set or reset, "permanently reset" when a session setting turns it off, "not recognised" for the rest. Mode 2026 with a hold limit of 0 is "not recognised". |

neovim and tmux use these answers to find true colour, the clipboard and
synchronized output without `TERM=xterm-kitty`. Setting that terminal type is
the worse way: it needs kitty's terminfo on the host and promises features
KiTTY++ does not have (see [Inline images](#inline-images)).

## Understood without anything on the host

Programs use these sequences by themselves. The host needs no setup.

| Feature | Sequence | Programs | KiTTY++ setting |
|---|---|---|---|
| kitty keyboard protocol | `CSI > flags u`, `CSI ? u` | pi, neovim | none: only for a program that requests it |
| xterm modifyOtherKeys | `CSI > 4 ; 2 m` | neovim, vim | none: only for a program that requests it |
| Light or dark background | mode 2031, `CSI ? 996 n` | neovim | none |
| Cursor shape | DECSCUSR, `CSI Ps SP q` | vim, neovim (bar in insert mode) | `CSI 0 SP q` gives back the session's cursor (**Window > Appearance**) |
| Synchronized output | mode 2026, DCS `ESC P = 1 s` / `ESC P = 2 s` (tmux sends it under `TERM=xterm-kitty`), mintty's `ESC P = 1 ; N s` | neovim, tmux | **Terminal > Features > Synchronized output (mode 2026) max hold, ms** (`SyncOutputHoldMs`). 0 turns it off |
| True colour | SGR `38;2;r;g;b` and the colon form `38:2::r:g:b` (and 48) | neovim, most | none |
| Colour queries | OSC 4, 10, 11, 12 with `?` | vim, neovim (light or dark scheme) | none. Setting colours this way is not supported |
| Focus reports | DECSET 1004 | vim, tmux `focus-events`, far2l | **Terminal > Features > Disable focus reporting**, unticked for new sessions. Sessions saved by 0.85.1.12 and 0.85.1.13 stored it ticked: untick it there to get the reports. |

## Inline images

The host needs nothing besides the program that draws: the three protocols
travel in the terminal stream like text. A program picks a protocol as
follows:

- **Sixel** is found through the device attributes (`CSI c`). KiTTY++
  reports Sixel there while **Terminal > Features > Report as a VT220 with
  this session's features (CSI c)** and **Images > Show inline images
  (Sixel)** are on (the default). With the first one off, the answer to
  `CSI c` is `ESC [ ? 6 c` and programs do not find Sixel. Select it by
  option (`chafa -f sixels`). `timg` without options uses Sixel in KiTTY++.
- **kitty graphics and iTerm2** are found by name. Programs look for
  `TERM=xterm-kitty`, or match the terminal's name (`CSI > q`, answered
  `KiTTY++ <version>`) against a list that does not contain KiTTY++ yet.
  Select the protocol by option: `timg -pk` (kitty), `timg -pi` (iTerm2),
  `chafa -f kitty`. Setting the session's terminal type to `xterm-kitty`
  (**Connection > Login > Terminal details > Terminal-type string**) also
  works. It needs kitty's terminfo on the host (Debian/Ubuntu:
  `kitty-terminfo`). It also promises programs a few kitty features KiTTY++
  does not have (curly and coloured underlines, kitty's remote control).

Inside tmux, pictures need passthrough (`set -g allow-passthrough on`,
tmux 3.3 and later) and a program that wraps its sequences for tmux (chafa
and timg do when they detect tmux). tmux does not keep the pictures on its
redraws. Sixel inside tmux needs a tmux built with Sixel support (3.4 and
later). Not measured here.

## Shell integration (bash, zsh, fish, ksh, tcsh)

One snippet per shell sends two sequences before every prompt (ksh and tcsh
send only the first):

- **OSC 7**, the current directory. Drag-and-drop uploads, *Send File*,
  *Start WinSCP* and *Start FileZilla* use it when tracking is on.
- **OSC 133**, the prompt marks: `A` (a prompt starts), `C` (a command's
  output starts) and `D;<exit code>` (the command finished, not sent after an
  empty Enter). A prompt ends a program's *working* or *blocked* status
  (OSC 7501). With the marks, **Alt+PgUp** / **Alt+PgDn** jump between
  prompts, **Alt+Shift+PgUp** / **Alt+Shift+PgDn** jump between failed
  commands and **Alt+End** selects a command's output. A failed command is
  marked red (**Terminal > Shell Integration > Mark failed commands (OSC
  133)**). **Alt+Home** selects the command line itself. It needs the
  optional `B` mark (the start of the typed command): one more line per
  shell, below. The keys are actions on **Application > KiTTY++ Settings >
  Keys & Mouse > Shortcuts**.

Many setups send OSC 7 already: Starship, several oh-my-zsh and oh-my-posh
themes, `ble.sh` and the `vte.sh` that some Linux distributions install in
`/etc/profile.d/`. Sending it twice does no harm.

Inside tmux and GNU screen the snippets wrap each sequence, as both need.
zellij drops the sequences, wrapped or not. Details:
[tmux, screen, zellij and dtach](#tmux-screen-zellij-and-dtach).

### bash: end of `~/.bashrc`

```bash
# KiTTY++ shell integration: current directory (OSC 7), prompt marks (OSC 133).
__kpp_osc() {
    if [ -n "$TMUX" ]; then printf '\033Ptmux;\033\033]%s\007\033\\' "$1"
    elif [ -n "$STY" ]; then printf '\033P\033]%s\007\033\\' "$1"
    else printf '\033]%s\007' "$1"; fi
}
__kpp_prompt() {
    local ec=$?
    [ -n "$__kpp_ran" ] && __kpp_osc "133;D;$ec"
    __kpp_ran=$__kpp_always
    __kpp_osc "133;A"
    __kpp_osc "7;file://${HOSTNAME}${PWD}"
    return $ec
}
case "$PROMPT_COMMAND" in
  *__kpp_prompt*) ;;
  *) PROMPT_COMMAND="__kpp_prompt${PROMPT_COMMAND:+; $PROMPT_COMMAND}" ;;
esac
# Output starts (133;C), and a command ran: PS0, before each command (bash 4.4+).
if (( BASH_VERSINFO[0] > 4 || (BASH_VERSINFO[0] == 4 && BASH_VERSINFO[1] >= 4) )); then
    __kpp_C=$(__kpp_osc "133;C")
    case "$PS0" in
      *__kpp_C*) ;;
      *) PS0='${__kpp_ran[__kpp_ran=1]}${__kpp_C}'"$PS0" ;;
    esac
else
    __kpp_always=1      # no PS0: every prompt reports the exit code
fi
```

**Optional: the command's start (`133;B`)**, needed by **Alt+Home** (select
the command line). It goes at the end of `PS1`, so it must come after
anything that sets the prompt. Prompt themes (Starship, oh-my-posh, `ble.sh`)
rewrite `PS1` on every prompt and drop it. With such a theme, put the mark
into the theme's own prompt string. bash expands the variable after it has
processed the backslashes in `PS1`, so the tmux and screen wrapping survives.

```bash
# Optional: the start of the typed command (133;B), for Alt+Home. Last, after
# any prompt theme.
__kpp_B=$(__kpp_osc "133;B")
case "$PS1" in
  *__kpp_B*) ;;
  *) PS1="$PS1"'\[${__kpp_B}\]' ;;
esac
```

### zsh: end of `~/.zshrc`

```zsh
# KiTTY++ shell integration: current directory (OSC 7), prompt marks (OSC 133).
__kpp_osc() {
    if [[ -n $TMUX ]]; then printf '\033Ptmux;\033\033]%s\007\033\\' "$1"
    elif [[ -n $STY ]]; then printf '\033P\033]%s\007\033\\' "$1"
    else printf '\033]%s\007' "$1"; fi
}
__kpp_preexec() { __kpp_ran=1; __kpp_osc "133;C"; }
__kpp_precmd() {
    local ec=$?
    [[ -n $__kpp_ran ]] && __kpp_osc "133;D;$ec"
    __kpp_ran=
    __kpp_osc "133;A"
    __kpp_osc "7;file://${HOST}${PWD}"
}
autoload -Uz add-zsh-hook
add-zsh-hook preexec __kpp_preexec
add-zsh-hook precmd __kpp_precmd
```

**Optional: the command's start (`133;B`)**, needed by **Alt+Home** (select
the command line). It goes at the end of `PS1`, so it must come after
anything that sets the prompt. Prompt themes (oh-my-zsh, powerlevel10k,
Starship) rewrite `PROMPT` on every prompt and drop it. With such a theme,
put the mark into the theme's own prompt string.

```zsh
# Optional: the start of the typed command (133;B), for Alt+Home. Last, after
# any prompt theme.
[[ $PS1 == *$']133;B'* ]] || PS1+="%{$(__kpp_osc '133;B')%}"
```

### fish: `~/.config/fish/config.fish`

fish 4 sends the OSC 133 marks `A`, `C` and `D` itself, the exit code
included. The `A` below is for older versions and does no harm twice. Older
fish versions get no output or failed-command marks.

```fish
# KiTTY++ shell integration: current directory (OSC 7), prompt marks (OSC 133).
function __kpp_osc
    if set -q TMUX
        printf '\033Ptmux;\033\033]%s\007\033\\' $argv[1]
    else if set -q STY
        printf '\033P\033]%s\007\033\\' $argv[1]
    else
        printf '\033]%s\007' $argv[1]
    end
end
function __kpp_prompt --on-event fish_prompt
    __kpp_osc "133;A"
    __kpp_osc "7;file://"(hostname)"$PWD"
end
```

**Optional: the command's start (`133;B`)**, needed by **Alt+Home** (select
the command line). fish does not send it. It goes at the end of the prompt,
so it must come after anything that defines `fish_prompt`. Prompt themes
(tide, Starship, oh-my-posh) replace the function and drop it.

```fish
# Optional: the start of the typed command (133;B), for Alt+Home. Last, after
# any prompt theme.
if not functions -q __kpp_prompt_orig
    functions -c fish_prompt __kpp_prompt_orig
    function fish_prompt
        __kpp_prompt_orig
        __kpp_osc "133;B"
    end
end
```

To activate the snippet, reconnect or source the file.

### ksh (ksh93 and mksh): end of `~/.kshrc` or `~/.mkshrc`

The directory only (OSC 7). ksh has no hook around a command, so it gets no
prompt marks. The sequence goes from `PS1` straight to the terminal, so the
prompt keeps its width.

```ksh
# KiTTY++ shell integration: current directory (OSC 7).
__kpp_h=$(hostname)
__kpp_osc7() {
    if [ -n "$TMUX" ]; then printf '\033Ptmux;\033\033]7;file://%s%s\007\033\\' "$__kpp_h" "$PWD"
    elif [ -n "$STY" ]; then printf '\033P\033]7;file://%s%s\007\033\\' "$__kpp_h" "$PWD"
    else printf '\033]7;file://%s%s\007' "$__kpp_h" "$PWD"; fi
}
case "$PS1" in
  *__kpp_osc7*) ;;
  *) PS1='$(__kpp_osc7 >/dev/tty)'"${PS1:-\$ }" ;;
esac
```

### tcsh: end of `~/.tcshrc`

The directory only (OSC 7). The snippet defines the `precmd` alias. An
existing `precmd` alias has to take the `printf` line into its own.

```tcsh
# KiTTY++ shell integration: current directory (OSC 7).
set __kpp_h = `hostname`
if ($?TMUX) then
    alias precmd 'printf "\033Ptmux;\033\033]7;file://%s%s\007\033\\" "$__kpp_h" "$cwd"'
else if ($?STY) then
    alias precmd 'printf "\033P\033]7;file://%s%s\007\033\\" "$__kpp_h" "$cwd"'
else
    alias precmd 'printf "\033]7;file://%s%s\007" "$__kpp_h" "$cwd"'
endif
```

### Notes

- **Directories KiTTY++ refuses.** A reported directory is used only when it
  is absolute and holds no control character (a tab, a newline, ESC and the
  like). Quotes and shell characters are taken as data, never run. A refused
  path keeps the previous directory (the home directory when there was
  none). The Terminal Window's Event Log gets one line with the reason.
- **Older snippets.** The OSC 7 snippet KiTTY++ published before
  (`__osc7_cwd`) keeps working. It can stay, or be replaced by the one above.
- **bash older than 4.4** has no `PS0`: no output mark. Every prompt reports
  the exit code, an empty Enter included.
- **Prompt themes** (oh-my-zsh, powerlevel10k, Starship) do not interfere:
  the snippets use the prompt hook, not `PS1`. The exception is the optional
  `B` line, which is part of `PS1` (see above).

## Program status (OSC 7501)

A program reports its state: working (with or without a percentage),
blocked (waiting for a permission, an answer or a login), done, failed or
idle. The specification is at
<https://www.superlogical.com/rex/docs/build/program-status>.

KiTTY++ shows the state on the window's taskbar button:

- **Overlay icon:** the most urgent state of all the window's reports: blocked
  (amber), failed (red), working (blue), done (green). Done and failed are
  removed once the window has been in front.
- **Progress bar:** the percentage while working, a busy bar without one.
  Yellow while blocked.
- **Flashing:** the button flashes when a program becomes blocked while the
  window is in the background.

These follow **Progress and status on the taskbar button (OSC 9;4, 7501)**.
OSC 9;4 uses the same bar: the last program to report determines it.

**Title bar:** `(45%)`, `(working)`, `(blocked)`, `(failed)` or `(done)` after
the title, under **Show status information in the title bar** (Application >
KiTTY++ Settings > Terminal, on by default).

**Notices:** blocked, done and failed raise a notice: "app: state", the
program's message below it and a **Go to the window** button. The session's
**Terminal > Notifications** setting decides when: When not focused (the
default) for a window in the background, Always also in front, Off never. At
most one notice every 2 seconds per window. A notice stays for **Notices stay
on screen, seconds** (Application > KiTTY++ Settings > Terminal, 15 by
default). While the title bar shows no status, the first such notice also
offers **Show it in the title**, once per installation. Each of these changes
is also a line in the Terminal Window's Event Log.

**Overlay:** while two or more jobs report, a panel at the top right of the
terminal lists them, under **Show the program status overlay** (same panel, on
by default). A job's id sets its place: `build/test` is drawn below `build`.

*Working* and *blocked* end at the next prompt (OSC 133, see the shell
snippets) and when the session ends. Without the snippets they stay until the
program reports again.

KiTTY++ sends one reply only: to the feature query `OSC 7501 ; ?`. The answer
is the same `?`, sent while anything shows a report: the taskbar button, the
title bar, the background notice or the session's desktop notifications.
Nothing a program reports is sent back.

Manual test:

```sh
b64() { printf '%s' "$1" | base64 | tr -d '\n'; }
printf '\033]7501;state=working:app=demo:progress=40\033\\'
printf '\033]7501;state=blocked:kind=question:app=demo:msg=%s\033\\' "$(b64 'Continue?')"
printf '\033]7501;state=done:app=demo\033\\'
printf '\033]7501;state=clear\033\\'
```

## Contexts (OSC 3008)

The host reports which program has control and how programs nest: a shell, a
command, `run0` taking root, a container, a virtual machine. The
specification is at
<https://uapi-group.org/specifications/specs/osc_context/>. systemd 257
and later sends it from `run0`, `systemd-nspawn`, `systemd-vmspawn` and
its shell profile script. Nothing else is needed on the host.

KiTTY++ keeps the contexts a session has open, up to 32 deep. Unknown or
malformed fields are ignored, the others kept. A field with a control
character is ignored. Ordinary resets (`ESC c`) leave the contexts alone. A
new connection starts with none. Nothing is sent back.

- **Notice for failed commands (OSC 3008)** (Terminal > Notifications,
  off by default): a `command` context that ends with
  `exit=failure` or `exit=crash` raises a notice with its command line
  (`cmdline=`, else `comm=`) and its `status=` or `signal=`, under the
  session's **Terminal > Notifications**. `exit=interrupt` raises
  none.
- **Red frame while the host reports root (OSC 3008)** (Terminal > Shell
  Integration, on by default): the title bar and border turn dark red while
  the innermost context runs as root. That is an `elevate` context without
  `targetuser=` (run0's default), `targetuser=root`, or a shell with
  `user=root` (a root login). A context deeper down with another `user=`
  ends it. Windows 11 only.
- **Tinted background as root or as a switched user (OSC 3008)** (same
  group, on by default): in the same cases the default background shifts
  a tenth of the way towards red. It shifts towards yellow while the
  innermost context runs as another user through a switch: an `elevate` or
  `chpriv` context with `targetuser=` (`run0 -u`), plus the contexts
  further in that keep that user. A login as another user is not tinted.
  Cells with their own colour keep it. OSC 11 reports the configured
  background.

Manual test:

```sh
printf '\033]3008;start=demo0;type=elevate;user=%s\033\\' "$USER"
printf '\033]3008;end=demo0\033\\'
printf '\033]3008;start=demo1;type=command;cmdline=false\033\\'
printf '\033]3008;end=demo1;exit=failure;status=1\033\\'
```

## tmux, screen, zellij and dtach

A multiplexer sits between the program and KiTTY++. tmux, GNU screen and
zellij draw the screen themselves and drop most of these sequences. dtach
only detaches and re-attaches. It passes everything on unchanged. Measured
with tmux 3.6, screen 4.09, zellij 0.44 and dtach 0.9, with a program sending
the plain sequence:

| Sequence | tmux, defaults | tmux, the 3 lines below | screen | zellij | dtach |
|---|---|---|---|---|---|
| OSC 52 clipboard | dropped | passed | dropped | passed | passed |
| OSC 8 hyperlinks | dropped | passed | dropped | dropped | passed |
| OSC 7, 133 (the shell snippets above) | dropped | passed (the snippets wrap) | passed (the snippets wrap) | dropped, wrapped too | passed |
| OSC 9, 777, 99 notices, 9;4 progress, 7501 status | dropped | wrapped only | wrapped only, at most 768 bytes | dropped, wrapped too | passed |
| Inline images: kitty graphics, iTerm2 OSC 1337, Sixel | not measured | not measured | not measured | not measured | not measured |

"Wrapped only": the sequence gets through only when the program wraps it for
the multiplexer, as the shell snippets and `kpp-osc` below do. Most programs
do not.

Inline images inside tmux need `allow-passthrough on` and a program that
wraps its sequences for tmux (chafa and timg do). Sixel needs tmux 3.4 or
later built with Sixel support. See [Inline images](#inline-images).

### tmux: `~/.tmux.conf`

```
set -g allow-passthrough on        # wrapped sequences (tmux 3.3 and later)
set -g set-clipboard on            # OSC 52 from programs inside tmux
set -as terminal-features ',xterm*:hyperlinks'   # OSC 8
```

The last line matches the terminal type KiTTY++ sends (Connection > Login >
Terminal details > Terminal-type string), `xterm` and `xterm-256color`
alike. Reload with `tmux source-file ~/.tmux.conf`, or start a new tmux
server.

### screen

No setting lets the plain sequences through. A wrapped sequence passes when it
is at most about 768 bytes long. A longer one is dropped whole: an OSC 52
copy of more than about 560 characters, or an OSC 7501 report with a long
message. For the clipboard, notices and program status, use tmux or dtach.

### zellij

Passes OSC 52 by itself. It drops the rest, wrapped or not, so neither the
shell snippets nor `kpp-osc` get through. Inside zellij there is no current
directory for uploads, no prompt marks, no notices, no progress and no
program status.

### dtach

Passes every sequence, of any length, with no setting. It keeps no screen.
Output a program sends while no window is attached is lost, a notice
included. A full-screen program redraws when a window attaches again
(`-r winch`). For re-attaching per window, see
[TERMINAL-REATTACH.md](TERMINAL-REATTACH.md).

### Wrapping signals from scripts: `kpp-osc`

With this helper, a script (a backup, a build, a long copy) can send
notices, progress and status through tmux and screen (not through zellij).
The helper writes to the terminal directly, so it also works from a script
whose output is redirected.

```sh
#!/bin/sh
# ~/.local/bin/kpp-osc   (chmod +x)
# Send one OSC sequence to the terminal, wrapped for tmux and screen.
#   kpp-osc '9;Backup finished'            a notice
#   kpp-osc '9;4;1;50'                     taskbar progress 50 %
#   kpp-osc '7501;state=done:app=backup'   program status
seq=$1
if [ -n "$TMUX" ]; then
    out=$(printf '\033Ptmux;\033\033]%s\007\033\\' "$seq")
elif [ -n "$STY" ]; then
    out=$(printf '\033P\033]%s\007\033\\' "$seq")
else
    out=$(printf '\033]%s\007' "$seq")
fi
printf '%s' "$out" > /dev/tty 2>/dev/null || printf '%s' "$out"
```

A program that writes the sequences itself, such as a coding agent, cannot be
wrapped from the shell. Its notices, progress and status reach KiTTY++ only
outside tmux, screen and zellij, or under dtach.

## Sending notifications and progress manually

```sh
printf '\033]9;Build done\007'                  # OSC 9 notice
printf '\033]777;notify;Backup;Finished\007'    # OSC 777: title, text
printf '\033]9;4;1;50\007'                      # taskbar progress 50 %
printf '\033]9;4;0\007'                         # progress off
```

Inside tmux or screen use `kpp-osc` instead of `printf`:
`kpp-osc '9;Build done'`.
