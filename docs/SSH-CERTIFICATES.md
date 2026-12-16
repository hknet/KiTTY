# SSH certificates with KiTTY++

An SSH certificate is a public key plus a statement about that key, signed by
a **certification authority (CA)**. Each server trusts one CA instead of a
copy of every user's public key in `~/.ssh/authorized_keys`. Every key the CA
signed is accepted until its certificate expires.

The two halves work independently:

| | Proves | Configured on |
|---|---|---|
| **User certificates** | a CA vouches for the user's key: the server accepts it without a copy of it | the key: a certificate. The server: trust in the user CA |
| **Host certificates** | a CA vouches for the server's host key: no "host key is not cached" prompt | the server: a host certificate. The client: trust in the host CA |

KiTTY++ supports both. This page covers the KiTTY++
side and the OpenSSH server side. Every procedure here was run against a real
`sshd`.

## Moving from classic KiTTY or PuTTY

Classic KiTTY is built on a PuTTY without certificate support: no certificate
items in the key generator, no certificate fields in the configuration box
(the report *"DetachedCertificate supported in PuTTY but not in KiTTY"*).

KiTTY++ is built on PuTTY 0.85 and has all of it, the detached form included:
*Connection → SSH → Auth → Credentials* → **"Certificate to use with the
private key (optional)"**. A saved session stores it under the keyword
`DetachedCertificate`, the keyword PuTTY uses. A session migrated from PuTTY
keeps its certificate setting.

**Not migrated: host CA records.** They are stored per user, not per session,
in KiTTY++'s own registry area. After a move from PuTTY, add the trusted host
CAs again under *Connection → SSH → Host keys → Configure host CAs*. User
certificates are not affected: they live in the key file or in the session.

## Where certificates are handled

| Where | What |
|---|---|
| **kittygen** (GUI) | `Key` menu → **Add certificate to key** / **Remove certificate from key**: the certificate is stored in the `.ppk` |
| **kittygen-cli** | `--certificate <file>`, `--remove-certificate`, `-O cert-info`, the fingerprint types `sha256-cert` / `md5-cert` |
| **Configuration box** | *Connection → SSH → Auth → Credentials* → **"Certificate to use with the private key (optional)"**: a certificate in a separate file, beside an ordinary `.ppk` |
| **Configuration box** | *Connection → SSH → Host keys* → **"Configure host CAs"**: the CAs trusted to certify **host** keys |
| **Command line** | `-i <key.ppk> -cert <certificate>` for `kitty.exe`, `klink.exe`, `kscp.exe`, `ksftp.exe` |

Host CA records are stored per user, not per session: under
`HKCU\Software\kapper.net\KiTTY\SshHostCAs`, or in the folder `SshHostCAs\`
of the configuration directory in [portable mode](KITTY-PORTABLE.md).

**User certificate: in the key file or detached**

- **In the `.ppk`** (kittygen *Add certificate to key*). One file to copy.
  Every session that uses the key sends the certificate. A renewed
  certificate is imported into the key file again.
- **Detached** (*Certificate to use with the private key*, or `-cert`). The
  `.ppk` stays unchanged. A renewed certificate replaces one file. Suited to
  short-lived certificates.

## Certificate types

| Key type | Certificate name | Defined by |
|---|---|---|
| Ed25519, ECDSA, RSA, DSA | `<key type>-cert-v01@openssh.com` | OpenSSH |
| FIDO Ed25519, FIDO ECDSA P-256 | `sk-ssh-ed25519-cert-v01@openssh.com`, `sk-ecdsa-sha2-nistp256-cert-v01@openssh.com` (user certificates only) | OpenSSH |
| FIDO ECDSA P-384 | `sk-ecdsa-sha2-nistp384-cert-v01@openssh.com` (user certificates only) | OpenSSH's development version (in no release yet) |
| ML-DSA-44 + Ed25519 | `ssh-mldsa44-ed25519-cert` | OpenSSH 10.6 |
| ML-DSA-44 + Ed25519 | `ssh-mldsa44-ed25519-cert-v01@openssh.com` (host certificates only) | OpenSSH 10.4 and 10.5 |
| ML-DSA-87 + ECDSA P-384 | `ssh-mldsa87-p384-cert` | OpenSSH's development version (in no release yet) |
| Ed448 | `ssh-ed448-cert` | the IETF draft draft-ietf-sshm-cert, CycloneSSH |
| Ed448 | `ssh-ed448-cert-v01@openssh.com` | the AsyncSSH library (Python), **not OpenSSH** |

The ML-DSA and Ed448 certificates are new in 0.85.1.24: host certificates,
user certificates, CA keys. A CA of one key type certifies keys of another
(an ML-DSA CA for an Ed25519 key, an Ed25519 CA for an ML-DSA key).

OpenSSH 10.4 and 10.5 name the ML-DSA-44 key
`ssh-mldsa44-ed25519@openssh.com`. Long-term-support distributions keep
these releases. KiTTY++ accepts their host certificates and their CA keys,
also as the CA of an Ed25519 user certificate. KiTTY++ reads no key file
of that name, so a user certificate of that type is not supported. These
releases enable ML-DSA in none of their default lists: on the server,
`HostKeyAlgorithms` and `CASignatureAlgorithms` must list it.

Ed448 keys are standard: `ssh-ed448`, RFC 8709. Their certificate is
named `ssh-ed448-cert` in the IETF draft "SSH Certificate Format"
(draft-ietf-sshm-cert, not yet an RFC), the name CycloneSSH uses. The
AsyncSSH library (Python) uses `ssh-ed448-cert-v01@openssh.com` for the
same format. That name ends in `@openssh.com` but is not OpenSSH's, as
OpenSSH has no Ed448. KiTTY++ accepts both names. The tests check Ed448
certificates against AsyncSSH ([SSH-SECURITY.md](SSH-SECURITY.md) section 6).

DSA host certificates (`ssh-dss-cert-v01@openssh.com`, SHA-1, 1024 bits):
refused by default, as draft-ietf-sshm-cert section 6 recommends. On per
CA record: *Connection → SSH → Host keys → Configure host CAs*, **Accept
DSA host certificates (ssh-dss-cert, SHA-1)**. Default: off, also for CA
records stored before 0.85.1.24. With the setting off, kitty.exe, klink,
kscp and ksftp do not offer the type. kageant's destination rules apply the
same setting. The setting also applies to a host certificate of any type
signed by a DSA CA key. A server with a plain DSA host key is verified by
that key.

## How to certify a key

The CA signs the **public** half. The private key stays on its machine. The
CA never needs it.

### kittygen

1. **Generate** a key, or load an existing `.ppk`.
2. Hand the public half to the CA operator:
   - the box **"Public key for pasting into OpenSSH authorized_keys file"**
     holds the one-line OpenSSH format a CA expects, or
   - **Save public key** writes the RFC 4716 format. Convert it with
     `ssh-keygen -i -f saved.pub > key.pub` for a CA that expects one line.
3. The CA operator returns a `*-cert.pub` file.
4. **Key → Add certificate to key**, select that file. The key type changes
   to the certificate type, for example `ssh-ed25519-cert-v01@openssh.com`.
5. **Save private key**: the `.ppk` now holds the certificate.

`Key → Remove certificate from key` reverses step 4.

### kittygen-cli

```
:: 1. generate a key (or use an existing .ppk)
kittygen-cli -t ed25519 -o mykey.ppk

:: 2. export the public half in OpenSSH one-line format: the CA signs this
kittygen-cli -L mykey.ppk -o mykey.pub

:: 3. ... the CA signs mykey.pub and returns mykey-cert.pub ...

:: 4. store the certificate in the key file
kittygen-cli --certificate mykey-cert.pub -o mykey-cert.ppk mykey.ppk

:: check the result
kittygen-cli -l mykey-cert.ppk
ssh-ed25519-cert-v01@openssh.com 255 SHA256:x4DVPaC5Y7XgtwPL7JMp4tKp9PZC/3k8/nz3dUmvgYA

:: all fields of the certificate
kittygen-cli -O cert-info mykey-cert.ppk
```

`--remove-certificate` writes a plain key file again.

### How to run a CA with OpenSSH

The CA is an SSH key pair. Keep its private half offline or in a protected
store.

```
ssh-keygen -t ed25519 -f user_ca -C "user CA"      # once, protect the private half
ssh-keygen -s user_ca -I alice -n alice,deploy -V +52w alice.pub
```

- `-I`: the identity in the server logs. Use a traceable value.
- `-n`: the **principals**, the accounts the certificate is valid for.
  This list replaces `authorized_keys`.
- `-V`: the validity period. A certificate without expiry loses most of the
  benefit. Typical: `+52w` for people, hours or days for automation.

## How to configure the server (OpenSSH `sshd`)

Trust the CA and map principals to accounts:

```
# /etc/ssh/sshd_config
TrustedUserCAKeys        /etc/ssh/user_ca.pub
AuthorizedPrincipalsFile /etc/ssh/principals/%u

# optional: certificates only, no authorized_keys
AuthorizedKeysFile       none
```

`/etc/ssh/user_ca.pub` is the **public** half of the CA key.
`/etc/ssh/principals/alice` lists the principals accepted for the account
`alice`:

```
alice
deploy
```

A certificate is accepted when the CA signed it, it is within its validity
period and one of its principals is in that file. Reload `sshd` afterwards
(`sudo systemctl reload ssh`).

A new user needs a signed key only. A departing user needs no change on any
server once the CA stops signing. Revocation before expiry: `RevokedKeys` in
`sshd_config(5)`, below.

## How to set up host certificates

Sign the server's host key with a **host** CA (option `-h`):

```
ssh-keygen -t ed25519 -f host_ca -C "host CA"
ssh-keygen -s host_ca -I web01 -h -n web01.example.com,10.0.0.5 -V +52w \
           /etc/ssh/ssh_host_ed25519_key.pub
```

```
# /etc/ssh/sshd_config
HostKey         /etc/ssh/ssh_host_ed25519_key
HostCertificate /etc/ssh/ssh_host_ed25519_key-cert.pub
```

Trust the CA once on the client:

- **KiTTY++:** *Connection → SSH → Host keys* → **Configure host CAs**. Fill
  in **Name for this CA (shown in log messages)**, paste the CA's public key
  into **Public key of certification authority** (or *Read from file*), set
  **Valid hosts this key is trusted to certify** to a wildcard expression
  such as `*.example.com`. The expression limits the CA to its own hosts.
  **Save**, then **Done**.
- **OpenSSH:** one line in `known_hosts`:
  ```
  @cert-authority *.example.com ssh-ed25519 AAAAC3Nz...   host CA
  ```

New and rebuilt servers are trusted from the first connection: no
fingerprint prompt, no stale cached key.

### Host certificates without names

Sign every host key **with its names** (`-n`). A host certificate signed
without `-n` holds no names. OpenSSH up to 10.2 accepted it for every host.
OpenSSH 10.3 and later accept it for no host ([release notes](https://openssh.org/txt/release-10.3)). KiTTY++ follows OpenSSH 10.3 and later in kitty.exe, klink, kscp, ksftp and in kageant's destination
rules. A CA can issue such a certificate by mistake. A stolen one lets one
server pose as any host in the CA's **Valid hosts**.

Result for such a server: the host key prompt for a certificate no trusted
CA signed (*WARNING - POTENTIAL SECURITY BREACH!*), unless its key is
already cached. `-batch` refuses the connection. The Terminal Window's Event
Log shows the reason: `Rejected host key certificate: Certificate holds no
host names: KiTTY++, like OpenSSH 10.3 and later, accepts it for no host ("Accept
certificates without names" is off for its CA)`.

Fix: sign the host keys again with their names, as above
(`ssh-keygen -s host_ca -h -n web01.example.com,10.0.0.5 ...`).

Exception per CA: **Accept certificates without names (any host in Valid
hosts)** in the CA's record (*Application → Security → Certificate
Authorities*), off by default. When set, a certificate of that CA without
names is valid for every host in its **Valid hosts**, as before OpenSSH
10.3.

> **Warning:** this setting reopens the gap OpenSSH 10.3 closed. Any server
> with a certificate without names from that CA (stolen, or issued by
> mistake) can pose as every host in **Valid hosts**. Set it only for a CA
> under the same administration. Clear it once the CA's host keys are signed
> again with names.

kittygen's **Certificate info...** and `kittygen-cli -O cert-info` show a
warning line in place of the empty name list. **Add certificate to key**
warns when it attaches such a certificate.

## How to test in a lab first

A temporary `sshd` on a spare port is enough. This is the lab this page was
verified against (Linux or WSL):

```bash
mkdir -p /tmp/certlab/principals && cd /tmp/certlab

ssh-keygen -q -t ed25519 -N '' -C user-ca -f user_ca
ssh-keygen -q -t ed25519 -N '' -C host-ca -f host_ca
ssh-keygen -q -t ed25519 -N '' -C lab-host -f ssh_host_ed25519_key
ssh-keygen -s host_ca -I lab-host -h -n localhost,127.0.0.1 -V +1d \
           ssh_host_ed25519_key.pub
echo kittylab > principals/$USER
chmod 600 user_ca host_ca ssh_host_ed25519_key

cat > sshd_config <<EOF
Port 2222
ListenAddress 127.0.0.1
HostKey /tmp/certlab/ssh_host_ed25519_key
HostCertificate /tmp/certlab/ssh_host_ed25519_key-cert.pub
TrustedUserCAKeys /tmp/certlab/user_ca.pub
AuthorizedPrincipalsFile /tmp/certlab/principals/%u
AuthorizedKeysFile none
PasswordAuthentication no
UsePAM no
StrictModes no
PidFile /tmp/certlab/sshd.pid
EOF

/usr/sbin/sshd -f /tmp/certlab/sshd_config -E /tmp/certlab/sshd.log
```

A non-root `sshd` accepts logins only for the user that started it. That is
enough here. Sign a KiTTY++ key with `user_ca` for the principal `kittylab`,
attach the certificate, connect:

```
klink -ssh -P 2222 -i mykey-cert.ppk user@127.0.0.1
```

Two checks prove that the certificate is what gets accepted:

- the **same key without its certificate** must be refused
  (`AuthorizedKeysFile none` leaves no other way in)
- a certificate for a **different principal**, or one already expired, must
  be refused

Stop the lab with `kill $(cat /tmp/certlab/sshd.pid)`. Delete `/tmp/certlab`.

## How to revoke a certificate

**Revocation is server configuration.** A certificate is a statement of the
CA about a key. No client action takes it back. Deleting a `.ppk` on one
machine does not affect other copies.

**Short validity is the simplest revocation.** A certificate signed with a
short validity (`ssh-keygen -s ca -V +8h …`) expires on its own. A site that
renews daily rarely needs a revocation list. Short lifetimes fail safe. A
revocation list works only on servers that have it.

**What to revoke:** a *key* (the key is retired, with all its certificates),
or a *certificate* by serial or identity (this issue is retired, the key may
be signed again). Serials exist only when the CA assigned them with `-z`.
Assign serials for this reason.

### The revocation list (KRL)

```sh
# 1. by key or certificate file
ssh-keygen -k -f /etc/ssh/revoked.krl alice.pub bob-cert.pub

# 2. by serial or identity, against the issuing CA
cat > /tmp/revoke.spec <<'SPEC'
serial: 42
serial: 100-199
id: alice@example.com
SPEC
ssh-keygen -k -f /etc/ssh/revoked.krl -s /etc/ssh/user_ca.pub /tmp/revoke.spec

# 3. add to an existing list (-u updates instead of replacing)
ssh-keygen -k -u -f /etc/ssh/revoked.krl carol-cert.pub

# 4. check a certificate against the list
ssh-keygen -Q -f /etc/ssh/revoked.krl alice-cert.pub
```

Then in `sshd_config`:

```
RevokedKeys /etc/ssh/revoked.krl
```

Reload `sshd`. A key in the list is refused **before** any CA trust is
checked. The list also covers keys without a certificate.

**Warning:** if `sshd` cannot read or parse the `RevokedKeys` file, OpenSSH
refuses **every** public-key authentication. It does not ignore the setting.
Run `sshd -t` after each change to avoid locking out all users.

### Other measures

| Situation | Action |
|---|---|
| The CA key is compromised | remove it from `TrustedUserCAKeys` (host CAs: the `@cert-authority` lines in `known_hosts`). No certificate it signed is accepted any more |
| A user leaves | remove the principal from `AuthorizedPrincipalsFile`. The certificate stays valid but matches no account |
| A host key leaked | narrow or remove the host CA record on the client: *Connection → SSH → Host keys → Configure host CAs* (see **Valid hosts** above) |

### Client side

KiTTY++ has no revocation list and needs none: the server judges user
certificates. Host certificates are judged by the trusted CAs. To stop
trusting a host CA, remove its record under *Configure host CAs*. The
records are per user, not per session: the removal affects every session.

The serial and identity for a revocation spec come from the certificate:
`ssh-keygen -L -f something-cert.pub` prints the serial, the key ID, the
principals and the validity period. For a certificate stored in a `.ppk`,
`kittygen-cli -O cert-info key.ppk` prints the same fields.

## Troubleshooting

| Symptom | Usual cause |
|---|---|
| `Server refused our key` | the certificate never reached the server: the `.ppk` holds no certificate, or the detached certificate field points to the wrong file |
| `Permission denied (publickey)` with the certificate loaded | principal mismatch (the `-n` name is not in `AuthorizedPrincipalsFile`), an expired certificate, or the server does not trust the CA |
| Host key prompt despite a host certificate | the CA record's **Valid hosts** expression does not match the host name of the connection. Common case: connecting by IP address while the expression lists host names. Or the certificate holds no names (see *Host certificates without names*): the Terminal Window's Event Log shows the reason |
| Certificate ignored | it belongs to another key: a certificate is bound to one public key. A regenerated key needs a new certificate |

Checks: `kittygen-cli -O cert-info key.ppk` on the client,
`ssh-keygen -L -f something-cert.pub` on any certificate file. On the
server, `LogLevel VERBOSE` in `sshd_config` logs the certificate identity
(`-I`) and the matched principal.

Clock skew matters: a certificate valid "from now" is not yet valid on a
server whose clock is a minute behind.
