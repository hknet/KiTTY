# Forwarding kageant's requests to other SSH agents

kageant can pass key requests on to other SSH agents on the same PC. A
program connected to kageant then gets one key list: kageant's keys
first, then the keys of each target in list order. A signature or a
removal for a key kageant does not hold goes to the first target that
lists the key. kageant's confirmation and its destination rules apply
before the request leaves kageant.

The full reference is in the help, kageant chapter, section "Forwarding
to other agents". This page covers the setup for each agent.

Requirement: Windows Vista or later. On Windows XP the Forwarding page is
greyed.

## Setup in kageant

1. kageant **Settings > Forwarding**.
2. **Add pipe...** for an agent on a named pipe (the name after
   `\\.\pipe\`), or **Add window** for an agent that holds the "Pageant"
   window.
3. **Up** and **Down** set the order. **Held by** and **Signer** show the
   program holding each target now.
4. **Targets: Trusted agents only** (the default) serves a target only
   while a KiTTY++ program or a program on the trusted list with the role
   `agent` holds it. **Trust...** adds the program of the selected row to
   that list (as an administrator).

kitty.ini: `[Agent] forwardtarget1`, `forwardtarget2`, ... with
`\\.\pipe\<name>` or `window`. `forwardlistwait` (1 to 30 s, default 2)
and `forwardsignwait` (5 to 300 s, default 60).

A window target needs **Settings > Security > Leave the Pageant window to
another program (KeeAgent, gpg-agent)**: kageant then creates no window of
its own.

Only one program can serve `\\.\pipe\openssh-ssh-agent`: the Windows
service OpenSSH Authentication Agent, KeeAgent, gpg-agent, Bitwarden or
kageant itself. A target on that pipe excludes **Serve the Windows
OpenSSH agent pipe** in kageant.

## The agents

| Agent | Target | Tested with | Notes |
|---|---|---|---|
| KeePass with KeeAgent | pipe `openssh-ssh-agent`, or window | KeeAgent 0.13.8 | its destination rules apply (pipe only, not after an RSA host key) |
| gpg-agent (Gpg4win) | pipe `openssh-ssh-agent`, or window | GnuPG 2.5.24 | |
| Windows OpenSSH agent | pipe `openssh-ssh-agent` | OpenSSH for Windows 9.5 | takes no key with destination rules |
| Another program's Pageant window | window | (the window path, with KeeAgent and gpg-agent) | |
| Bitwarden | pipe `openssh-ssh-agent` | Bitwarden desktop 2026.11.0 | keys served only while the vault is unlocked |
| 1Password | - | not tested | its agent serves keys only after a sign-in |

### KeePass with KeeAgent

1. Stop the Windows service OpenSSH Authentication Agent.
2. In KeeAgent's options turn on **Enable agent for Windows OpenSSH**.
3. kageant: **Settings > Security > Leave the Pageant window to another
   program (KeeAgent, gpg-agent)**. KeeAgent checks for the Pageant window
   once, when KeePass loads it: with this setting KeePass and kageant can
   start in either order.
4. kageant: **Add pipe...** `openssh-ssh-agent`. **Trust...** for
   KeePass.exe.

As a window target instead: steps 1 and 2 are not needed, **Add window**
in place of step 4.

KeeAgent checks its own destination constraints. kageant passes the
client's session-binds (`session-bind@openssh.com`) on to a pipe target
before each request. After a server with an RSA host key kageant passes
no binding on: KeeAgent 0.13.8 checks such a binding as `ssh-rsa` only
and its error path stops the connection. A key with destination rules in
KeeAgent then fails at such a server. Version tested: KeeAgent 0.13.8.
A later version: not tested, the rule stays until a test shows its check
of `rsa-sha2-256` and `rsa-sha2-512` signatures works.

### gpg-agent (Gpg4win)

1. In `%APPDATA%\gnupg\gpg-agent.conf`: `enable-win32-openssh-support`
   for the pipe, `enable-putty-support` for the window.
2. The keys for SSH: their keygrips in `%APPDATA%\gnupg\sshcontrol`.
3. Restart gpg-agent: `gpgconf --kill gpg-agent`, then
   `gpg-connect-agent /bye`.
4. For the pipe: stop the Windows service OpenSSH Authentication Agent,
   kageant **Add pipe...** `openssh-ssh-agent`. For the window: kageant
   **Leave the Pageant window to another program**, **Add window**.
5. **Trust...** for gpg-agent.exe.

### Windows OpenSSH agent (the service ssh-agent)

1. Start the service OpenSSH Authentication Agent. kageant's **Serve the
   Windows OpenSSH agent pipe** stays off.
2. kageant **Add pipe...** `openssh-ssh-agent`, **Trust...** for
   `C:\Windows\System32\OpenSSH\ssh-agent.exe`.

The service (9.5) refuses a key added with destination rules: only
kageant's own rules apply.

### Bitwarden

1. Stop the Windows service OpenSSH Authentication Agent. kageant's
   **Serve the Windows OpenSSH agent pipe** stays off.
2. Bitwarden: **File > Settings**, tab **App settings (all accounts)**,
   **Enable SSH agent**. The SSH keys: vault items of the type SSH key.
3. kageant **Add pipe...** `openssh-ssh-agent`, **Trust...** for
   Bitwarden.exe.

Bitwarden serves its keys only while its vault is unlocked. Tested with
**Ask for authorization when using SSH agent** set to **Never**.

### 1Password

Not tested: its agent serves keys only after a sign-in.

## Not a target

- **KeePassXC**: no agent. It adds its keys to an agent: to kageant, see
  [AGENT-INTEROP.md](AGENT-INTEROP.md).
- **Agents in WSL** (`ssh-agent` on a Unix socket): kageant forwards to
  Windows pipes and the Pageant window only.
- **kageant's own pipes**: kageant never forwards to a pipe or window it
  holds itself.
- **Windows XP**: forwarding is off. XP does not report the program
  holding a pipe.
