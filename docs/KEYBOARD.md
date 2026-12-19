# The keyboard: from key press to bytes

A terminal has no keys. What travels to the remote machine is a sequence of
**bytes**. *Terminal → Keyboard* controls which bytes a key produces. Most
"this key does nothing" reports are a mismatch between the sequence KiTTY++
sends and the one the remote program expects.

This page describes the path of a keystroke, then each setting on that panel,
then common problems.

---

## The path of one keystroke

1. **Windows** turns the physical key into a virtual key code plus modifier
   state. On an international layout it may turn it into a *character* first:
   AltGr+Q is `@` on a German keyboard before KiTTY++ sees anything.
2. **KiTTY++** decides whether the keystroke is for *itself* (a shortcut, a
   hotkey, a menu accelerator) or for the session.
3. If it is for the session, KiTTY++ encodes it: a printable character in the
   session's character set, or a **control sequence** for a key that has no
   character, such as F5, Home or Shift+Right.
4. Those bytes go down the connection. The remote program matches them
   against its **terminfo** entry for `$TERM` (see *Connection → Login →
   Terminal details → Terminal-type string*, `xterm` by default).

The settings below act in step 3. Step 4 is why "correct" means "what the
remote end expects", not "what looks tidy".

---

## The settings

### The Backspace key: `Control-H` or `Control-? (127)`

Which byte Backspace sends: `^H` (0x08) or DEL (0x7F). Modern Unix expects
DEL. Some embedded and older systems expect `^H`. If Backspace prints `^H` or
`^?`, or deletes in the wrong direction, change this setting. The remote
`stty erase` must match it.

Ctrl+Backspace always sends the *other* byte. Either byte can be produced
without changing the setting.

### The Home and End keys: `Standard` or `rxvt`

Two conventions for the same two keys. `Standard` sends the xterm/VT
sequences. `rxvt` sends rxvt's shorter ones. Select the one the host's
terminfo describes. If Home jumps to the wrong place in `vi` or `bash`, try
the other.

### The Function keys and keypad

The modes differ in how they handle **Shift** as well as in the base
sequences. This setting causes the most confusion.

| Mode | F1–F4 | F5–F12 | Shift+F1…F10 |
|---|---|---|---|
| `ESC[n~` (PuTTY's default) | `ESC[11~`…`ESC[14~` | `ESC[15~`…`ESC[24~` | folded into the number: F1 becomes F11 |
| `Linux` | `ESC[[A`…`ESC[[D` | `ESC[15~`… | as above |
| `Xterm R6` | `ESCOP`…`ESCOS` | `ESC[15~`… | as above |
| `VT400` | `ESC[11~`… | `ESC[15~`… | as above |
| `VT100+` | `ESCOP`…`ESCOS` | `ESC[15~`… | as above |
| `SCO` | `ESC[M`…`ESC[P` | `ESC[Q`… | separate SCO codes |
| **`Xterm 216+`** | `ESCOP`…, or `ESC[1;<mod>P` when modified | `ESC[<n>;<mod>~` | **modifier encoded, not folded** |

**`Xterm 216+` is the modern one.** It encodes Shift, Ctrl and Alt as a
*modifier parameter* instead of changing the key number. Every current
terminfo entry describes this encoding. Applications match against it.

### Shift/Ctrl/Alt with the arrow keys: `Ctrl toggles app mode` or `xterm-style bitmap`

`xterm-style bitmap` sends sequences of the form `ESC[1;<mod>C`. The remote
end can distinguish Ctrl+Right from Right. `Ctrl toggles app mode` is PuTTY's older
behaviour: Ctrl switches the arrows between normal and application mode
instead of being reported.

**KiTTY++ defaults to `xterm-style bitmap`**, unlike PuTTY. This setting makes
**Ctrl+Left/Right jump by word** in a shell. A terminal that folds the
modifier away loses this behaviour.

### Word navigation (Left/Right arrows): `Alt`, `Ctrl` or `Both`

A KiTTY++ addition on top of the setting above: which modifier means "move by
word". `Both` serves users who switch between habits from other terminals.

### Enter key sends CR LF

Off by default: Enter sends CR (`\r`) alone, as terminals always have. Some
line-based hosts and serial devices expect CR LF. This setting is for them. On
a host that does not expect it, the setting produces doubled blank lines.

### Shift+Enter sends LF

Off by default: Shift+Enter sends CR, as Enter does. On: Shift+Enter sends LF
(`\n`, as Ctrl+J). Programs such as Claude Code read LF as a new line in the
input. Only while no program has a keyboard protocol on (kitty keyboard
protocol, xterm modifyOtherKeys). With a protocol on, Shift+Enter is sent in
the protocol's encoding. Unchanged: Enter, Ctrl+Enter, Ctrl+Shift+Enter,
Alt+Enter, Enter on the numeric keypad. Session key `ShiftEnterSendsLF`.

Shift+Enter as a new line in Claude Code in a Local session (ConPTY):
[Claude Code in a WSL 2 Local session](CLAUDE-CODE-WSL.md).

### AltGr and Compose

Two unrelated settings with similar names:

- **"AltGr acts as Compose key"** is PuTTY's two-keystroke Compose feature.
- **"Disable AltGr: right Alt acts as Alt, not as a character key"** decides
  whether AltGr keeps composing characters (off, the default: AltGr+Q is `@`
  on a German layout) or acts as a plain Alt modifier (on). Turn it on only when needed Alt+key combinations are taken by the layout for characters.

### Initial state of cursor keys / numeric keypad: `Normal`, `Application`, `NetHack`

The *initial* state only. Full-screen programs switch these modes through the
connection. The setting only sets how a session starts. `NetHack` maps the
numeric keypad to `hjkl`-style movement.

---

## Troubleshooting

**"F13–F24 do nothing."** On current keyboards those keys *are*
Shift+F1…F12. terminfo defines them so: xterm's `kf13` is `ESC[1;2P` and
`kf24` is `ESC[24;2~`, the ordinary function key with the Shift modifier
encoded. Only **`Xterm 216+`** produces that. Every other mode folds Shift
into the key number: Shift+F1 arrives as F11. F13 and above cannot be
expressed.

Set *The Function keys and keypad* to `Xterm 216+` for the session. To make
it the starting mode for **new** sessions and for Default Settings, put
`funkeys=xterm216` in the `[KiTTY]` section of `kitty.ini`. Sessions already
saved keep the mode they were saved with. This prevents the keyboard of an
existing session from changing.

**"Ctrl+Left/Right does not jump by word."** This needs the arrow keys
reported with their modifier: see *Shift/Ctrl/Alt with the arrow keys*, which
KiTTY++ already defaults to. If it stopped working, that setting was changed,
or the host's `$TERM` does not describe modified arrows.

**"Backspace deletes forwards / prints ^H."** The Backspace setting and the
host's `stty erase` disagree. Change one of them, not both.

**"A key works in PuTTY but not here, or the other way round."** Compare the
*Terminal-type string* (*Connection → Login → Terminal details*) first. The
application matches terminfo for that name: `putty` and `xterm` behave
differently.

**"How to see what a key sends."** Run `cat -v` on the remote end and press
the key. The sequence is printed literally, `^[` being Escape. This turns "it
does nothing" into a reportable fact.

---

## KiTTY++'s own keys

KiTTY++ reserves some combinations for itself: shortcuts (*Application →
KiTTY++ Settings → Keys & Mouse → Shortcuts*), the session launcher's global
hotkeys and the special-command keys. Those never reach the session.
KiTTY++'s own shortcuts are off while far2l key events are on (below). If a
host application needs a combination KiTTY++ has taken, change or switch off
the shortcut: see [FEATURES.md](../FEATURES.md).

**Ctrl+Shift+F** opens the scrollback search's find bar (the `search`
shortcut). While the bar has the focus, nothing typed reaches the session.
Esc closes it. To pass Ctrl+Shift+F to a program, change or clear the
shortcut.

**Ctrl+Tab** switches only between windows that have "Switch Terminal Windows
using Ctrl+TAB" on (*Window → Behaviour*, off by default). `[KiTTY] ctrltab`
must not be `no`. A window with it off keeps Ctrl+Tab for the program inside
it.

## far2l key events

While far2l has its terminal extensions on, every key press and release goes
to it with left/right Ctrl and Alt, Shift, the lock states, virtual key, scan
code and the character the layout gives. Ctrl+Shift+arrows and similar
combinations work. While far2l's key events are on, KiTTY++'s own shortcuts
are off. The title then ends in `[far2l keys]`. A notice shows when they turn
on and off. A window locked by Protect keeps its keys locked. A terminal reset
ends the extensions.

Alt+F9 in far2l maximises and restores the window, from the real largest size
on its monitor.
