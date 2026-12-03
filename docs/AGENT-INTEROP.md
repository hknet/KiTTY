# kageant with other SSH tools

Programs that do not forward requests but hand keys to kageant or use it
as their agent. Forwarding to other agents:
[AGENT-FORWARDING.md](AGENT-FORWARDING.md).

## KeePassXC

KeePassXC holds SSH keys in its database and adds them to an agent when
the database opens. It is no agent of its own. Two ways lead into
kageant:

### "Use OpenSSH" (recommended)

1. kageant: **Settings > Agent > Serve the Windows OpenSSH agent pipe
   (ssh.exe, ssh-add, KeePassXC)**. When the Windows service OpenSSH
   Authentication Agent holds the pipe, **Windows OpenSSH service...**
   stops it.
2. KeePassXC: **Settings > SSH Agent > Enable SSH Agent integration**,
   **Use OpenSSH**.
3. In each entry with a key: the entry's SSH Agent settings, add the key
   when the database opens.

kageant knows the sender: the agent log records the add with
keepassxc.exe, kageant's add rules apply. kageant cannot forward to
another agent on `\\.\pipe\openssh-ssh-agent` at the same time.

### "Use Pageant"

1. kageant: **Settings > Security > Allow requests by window messages
   (PuTTY before 0.75)**. **Leave the Pageant window to another program**
   stays off: KeePassXC needs kageant's window.
2. KeePassXC: **Settings > SSH Agent > Enable SSH Agent integration**,
   **Use Pageant**.

A window message carries no sender: kageant cannot identify KeePassXC,
and every program on the PC can send such requests while the setting is
on. kageant treats them as requests of an unknown program. Use "Use
OpenSSH" where possible.

**Use both agents** sends each key to both. Each needs its setting above.
