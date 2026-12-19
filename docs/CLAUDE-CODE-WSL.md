# Claude Code in a WSL 2 Local session

This page shows how to set up a KiTTY++ **Local** session (ConPTY) that runs
a WSL 2 distribution, so that Claude Code works well in it: new lines in the
prompt, full colour, status in the title bar, clipboard and scrollback. Every
setting not named here can stay at its default.

Measured with Claude Code 2.1.353 in WSL 2 (Ubuntu 26.04) and KiTTY++ 0.85.
What ConPTY passes and drops is taken from
[FEATURES.md, Local programs (ConPTY)](../FEATURES.md#local-programs-conpty).

---

## Checklist

| What | Where | Value |
|---|---|---|
| Connection type | Session → **Other:** | **Local** |
| Command line | Session | `wsl.exe -d <distribution> --cd ~` |
| 24-bit colour | nothing to set | `COLORTERM=truecolor` (automatic) |
| Shift+Enter for new lines | Connection → Login → Environment | `TERM_PROGRAM` = `WezTerm` |
| Scrollback | Window | **Lines of scrollback**: 20000 or more |
| Read the history while Claude Code works | Window | untick **Reset scrollback on display activity** |
| Back to the prompt with a key | Window | tick **Reset scrollback on keypress** |
| `/copy` without a question each session (optional) | Window → Copy & Paste → Remote clipboard | writes: **Allow** |
| Keyboard | Terminal → Keyboard | defaults |

The sections below explain each line.

---

## 1. The session

Session panel, **Other:** → **Local**. **Command line**:
`wsl.exe -d Ubuntu --cd ~` (`wsl.exe -l` lists the distribution names).
Leave **Start folder** empty. Save the session.

A Local session runs through the Windows pseudo-console (ConPTY). ConPTY
stands between KiTTY++ and WSL and changes a few things on the way (see
[Limits of a Local session](#7-limits-of-a-local-session)). For everything
except those limits, a Local session behaves like any other saved session.

## 2. `TERM_PROGRAM` in the session environment

A Local session passes `COLORTERM=truecolor` and `TERM_PROGRAM=KiTTY++` into
WSL, as an SSH session does (**Application → KiTTY++ Settings → Terminal →
Send COLORTERM and TERM_PROGRAM**, on by default). Claude Code then draws
with 24-bit colour. Nothing to set for that.

For Shift+Enter, Claude Code needs its extended keyboard mode. On the
session's **Connection → Login → Environment** panel, add:

| Variable | Value |
|---|---|
| `TERM_PROGRAM` | `WezTerm` |

Save the session. This value replaces `TERM_PROGRAM=KiTTY++`. KiTTY++ adds
it to `WSLENV`, so `wsl.exe` passes it into the distribution. Nothing to
change in `~/.bashrc`. An older `alias claude='TERM_PROGRAM=WezTerm claude'`
or `export COLORTERM=truecolor` there does no harm and can be removed.

**Why WezTerm.** Claude Code turns its extended keyboard mode on in one of
two cases:

- The terminal answers its keyboard-protocol query before it answers the
  device query (`CSI c`). Through ConPTY that never happens, because ConPTY
  answers `CSI c` itself, before KiTTY++'s answer arrives.
- The environment holds a terminal Claude Code knows: `TERM_PROGRAM` is
  `WezTerm`, `kitty`, `ghostty` or `iTerm.app`, `TERM` is `xterm-kitty`, or
  `WT_SESSION` is set. `TERM_PROGRAM=KiTTY++` is not on its list.

KiTTY++ supports the protocol Claude Code then requests. With
`TERM_PROGRAM=WezTerm`, Shift+Enter gives a new line in a KiTTY++ Local
session (tested). The side effect: every program in this session believes
it runs in WezTerm. No difference from that has been found so far. Keep a
second Local session without the entry for other work. If a difference
turns up, remove the entry and use Ctrl+J for new lines.

**Without `TERM_PROGRAM=WezTerm`.** Tick **Terminal → Keyboard → Shift+Enter
sends LF** in the session. Shift+Enter then sends LF, the byte of Ctrl+J,
which Claude Code reads as a new line. Claude Code stays in its normal
keyboard mode. Ctrl+Enter keeps sending the prompt.

## 3. New lines in the prompt

| Key | Without `TERM_PROGRAM=WezTerm` | With `TERM_PROGRAM=WezTerm` |
|---|---|---|
| Enter | sends the prompt | sends the prompt |
| Ctrl+J | new line | new line |
| `\` then Enter | new line | new line |
| Shift+Enter | sends the prompt | new line |
| Ctrl+Enter | sends the prompt | sends the prompt |
| Alt+Enter | full screen (KiTTY++ default) | full screen (KiTTY++ default) |

Shift+Enter is the key most users expect, so `TERM_PROGRAM=WezTerm` is the
recommended setup. Ctrl+Enter sends the prompt even with it: KiTTY++ sends it as
Ctrl+Enter (`CSI 13;5u`). Claude Code treats that key as Enter (tested in
KiTTY++ and measured).

**Alt+Enter, if wanted as well.** KiTTY++ uses Alt+Enter to toggle full
screen (**Full screen on Alt-Enter**, `FullScreenOnAltEnter`, on by
default). With it unticked on the session's **Window → Behaviour** panel,
Alt+Enter reaches Claude Code as Esc+Enter, which Claude Code takes as a new
line (tested in KiTTY++). Full Screen stays in the window menu. This gives
up the full-screen key for a second new-line key, so it is not part of the
recommended setup.

## 4. Keyboard settings

The defaults on **Terminal → Keyboard** fit Claude Code. If a session was
changed, check:

- **Backspace key**: `Control-? (127)`.
- **Shift/Ctrl/Alt with the arrow keys**: `xterm-style bitmap` (Ctrl+Left
  and Ctrl+Right move by word in the prompt).
- **The Function keys and keypad**: `Xterm 216+` is the most complete. Claude
  Code does not use the function keys.
- **Enter key sends CR LF**: off.
- **Disable AltGr**: off on international layouts, so AltGr keeps typing
  `@`, `€` and `{`. Claude Code's Alt shortcuts (such as Alt+P and Alt+T)
  then work with the **left** Alt key.

**KiTTY++'s own keys.** None of KiTTY++'s default shortcuts take a key
Claude Code needs, except Alt+Enter (above). Ctrl+Up and Ctrl+Down change
the window's transparency. The function-key shortcuts (Shift+F2 … Ctrl+F12)
and Ctrl+Shift+F (search the scrollback) do not reach Claude Code. If a key
seems to do nothing, check **Application → KiTTY++ Settings → Keys & Mouse →
Shortcuts**.

## 5. Status, notices and the title

Claude Code reports its state with OSC 7501 when the terminal answers its
`OSC 7501 ; ?` query, which KiTTY++ does. It does so in a Local session too:
the answer may come late. Claude Code still accepts it. Measured: right
after the start, Claude Code reports
`state=blocked:app=claude-code:kind=permission` for the folder-trust
question.

KiTTY++ then shows:

- the state in the title bar: `(working)`, `(blocked)`, `(done)`;
- an icon and a progress bar on the taskbar button. The button flashes when
  Claude Code waits for a permission while the window is in the background;
- a notice near the clock when Claude Code is blocked, done or failed, with a
  **Go to the window** button.

Nothing to set: **Terminal → Notifications → Progress and status on the
taskbar button** and **Desktop notifications: When not focused** are the
defaults. Details:
[FEATURES.md, Program status](../FEATURES.md#program-status-osc-7501-and-prompt-marks-osc-133).

Claude Code can also send notices of its own (`/config` → notifications).
They would come on top of the status notices above, so leaving them as they
are is usually enough.

## 6. Clipboard, paste and scrollback

**`/copy` and copies from Claude Code** use OSC 52, which passes ConPTY.
KiTTY++ shows a question once per session before a program writes to the
clipboard (**Window → Copy & Paste → Remote clipboard**, writes: **Ask**).
For a local WSL session, **Allow** is reasonable. Leave reads at **Deny**:
Claude Code does not need them.

**Pasting into the prompt.** Ctrl+V, Shift+Ins and right-click paste as
usual. A paste of more than 5120 characters needs a confirmation first
(paste size guard, **Application → Security → Clipboard**, `pastesize` in
`[KiTTY]`). Raise the limit if long prompts are pasted often. 0: no
confirmation.

**Scrollback.** Claude Code writes the whole conversation into the
terminal's normal screen. The default of 2000 lines fills quickly. Set
**Window → Lines of scrollback** to 20000 or more. Ctrl+Shift+F searches it.

**Reading the history while Claude Code works.** Claude Code redraws its
screen all the time while it works (spinner, status line, output). With
**Window → Reset scrollback on display activity** ticked (the default), each
redraw jumps the view back to the bottom, so a part of the history that was
scrolled to cannot be read in peace. Untick it for a Claude Code session: the
view then stays where it was scrolled to while new output arrives.

Tick **Window → Reset scrollback on keypress** (off by default) as well. The
first key typed then brings the view back to the bottom, to the prompt or
the question Claude Code is waiting on. The key goes to it as usual.

## 7. Limits of a Local session

These come from ConPTY, not from KiTTY++ or Claude Code:

- **The keyboard query.** ConPTY answers the device query (`CSI c`) itself,
  so programs that check for the keyboard protocol before turning it on do
  not detect it. `TERM_PROGRAM=WezTerm` in
  [section 2](#2-term_program-in-the-session-environment) works around this
  for Claude Code. Programs that turn the protocol on without a
  query (the pi agent) need nothing.
- **Synchronized output** (`CSI ? 2026`) has no effect. Claude Code uses it
  to draw a screen in one piece. Without it, a redraw can flicker.
- **Images**: Sixel and kitty graphics are dropped. iTerm2 inline images pass.

An SSH session to the same distribution would avoid ConPTY, but it is not
recommended: by default WSL stops a distribution about 15 seconds after its
last `wsl.exe` program ends. The SSH session ends with it. After a
disconnect, the distribution is then unreachable until a `wsl.exe` is
started again. A Local session keeps the distribution running while it is
open, which is why this page uses one.

## 8. Checks

Run these in the WSL shell of the session:

```bash
echo $COLORTERM $TERM_PROGRAM   # truecolor WezTerm
```

**What a key sends:** type `cat -v`, press Enter, then the key, then Ctrl+C.
Outside Claude Code, Shift+Enter shows as an empty line (a plain Enter).
Ctrl+J as well. That is expected: the extended mode is on only while Claude
Code runs.

**In Claude Code:** type a word, press Shift+Enter, type another word.
Both words stay in the prompt on two lines. Enter sends them.
