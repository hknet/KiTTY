# SSH security in KiTTY++

For administrators and security-minded users. This page explains how
kitty.exe, klink, kscp, ksftp, kageant and kittygen protect an SSH
connection. It covers what each security setting does and what it does not
do, then the strictest configuration KiTTY++ offers and its cost. The
manual remains the reference for every single setting: this page links its
sections by title (`kitty.chm`).

KiTTY++ is built on PuTTY 0.85. The SSH protocol code comes from PuTTY.
KiTTY++ adds the host key store tools, the post-quantum warning, kageant's
destination rules, the agent checks and the Group Policy template.

- [1. The layers of an SSH connection](#1-the-layers-of-an-ssh-connection)
- [2. The settings, panel by panel](#2-the-settings-panel-by-panel)
- [3. The strictest configuration](#3-the-strictest-configuration)
- [4. Old servers without weaker defaults](#4-old-servers-without-weaker-defaults)
- [5. KiTTY++ and OpenSSH 10.6](#5-kitty-and-openssh-106)
- [6. The SSH servers KiTTY++ is tested against](#6-the-ssh-servers-kitty-is-tested-against)
- [7. Further reading](#7-further-reading)


## 1. The layers of an SSH connection

An SSH-2 connection is built in this order. Each layer protects against a
different attacker. None of them replaces another.

**Key exchange.** Client and server agree on a shared secret over the open
network. Every session key comes from it. It protects the confidentiality
of the whole session against a passive listener, also against one who
records the traffic today and attacks it later. A post-quantum hybrid key
exchange (ML-KEM or Streamlined NTRU Prime, each combined with a classical
elliptic-curve exchange) also protects against a future quantum computer
that decrypts recorded traffic ("store now, decrypt later"). It does not
authenticate the server: a key exchange with an attacker in the middle is
just as post-quantum as one with the real server. Authentication is the
job of the host key.

**Host key.** The server signs the key exchange with its host key. This
proves that the other end holds the private host key. It protects against
an active attacker in the middle only if the client checks the key against
a value it already trusts: a stored key, a manual host key, a fingerprint
compared out of band, or a certificate from a trusted CA. A key accepted
unchecked on first contact protects nothing on that first connection. Host
key signatures are classical today (Ed25519, ECDSA, RSA). An attacker
needs a quantum computer at the time of the connection to forge one: there
is no "store now, forge later". The OpenSSH project lists key agreement and
signatures as the parts of SSH a quantum computer affects
([openssh.com/pq.html](https://www.openssh.org/pq.html)).

**Cipher and MAC.** The session keys encrypt every packet and protect it
against changes. AES-GCM and ChaCha20-Poly1305 encrypt and authenticate in
one step. AES-CTR and AES-CBC use a separate MAC. This layer protects the
packets in transit. It does not protect against a weak key exchange (the
keys are only as secret as the exchange) or against an unchecked host key
(the packets then go to the attacker, well encrypted). The symmetric
ciphers are not the subject of the post-quantum warning.

**Strict key exchange.** The Terrapin attack (CVE-2023-48795) deletes
packets at the start of a connection unnoticed. Strict key exchange, which
both sides must support, stops it. Without it, ChaCha20-Poly1305 and CBC
ciphers with an encrypt-then-MAC (`-etm`) MAC are open to the attack.

**User authentication.** The client proves the user's identity: a public
key signature, a password, keyboard-interactive or GSSAPI (Kerberos). A key
signature covers the session identifier: a server cannot replay it to
another server (RFC 4252, section 7). A password reaches the server in
plain text inside the encrypted channel: a server posing as the real one
receives it. User authentication does not authenticate the server.

**Agent and forwarding.** kageant holds private keys and signs on request.
Any program that reaches its pipe can request a signature. Agent forwarding
lets a server request signatures from kageant for as long as the session
runs. A compromised server can then log in elsewhere with the user's keys. It
cannot copy them. kageant's confirmation, destination rules and session
binding limit what such a request achieves.


## 2. The settings, panel by panel

The algorithm lists are per session: each saved session holds its own.
The configuration paths below are those of the configuration box. Session
keys are the value names in the registry and in session files.

### The "warn below here" line

The Kex and Host keys panels each hold one list in order of preference
with one entry `-- warn below here --`. The Cipher panel holds two such
lists: the ciphers and the MACs.

**Does:** KiTTY++ offers every entry of the list to the server in list
order. The client's order decides: the first algorithm of the client's
list that the server also supports is used (RFC 4253, section 7.1). When
that algorithm sits below the line, kitty.exe shows a confirmation before
the connection goes on, once per algorithm and connection. Its text reads,
for a cipher:

```
The first cipher supported by the server
is single-DES, which is below the configured
warning threshold.
Do you want to continue with this connection?
```

`modalweakkeyconfirmation=no` in `[KiTTY]` shows it inline in the terminal
(type `yes`). klink, kscp and ksftp show it on the console with `(y/n)`.
With `-batch` they end the connection with "Cannot confirm a weak crypto
primitive in batch mode". With the inline form, a weak algorithm in a rekey
of a running session ends the connection: the terminal cannot take an
answer then. An algorithm accepted once is not prompted for again in the
same connection.

For an algorithm that an entry of its own put below the line in
0.85.1.24, the Terminal Window's Event Log (klink, kscp and ksftp:
standard error) also shows which entry to move. For example:

```
'ssh-rsa' is below the "warn below here" entry since KiTTY++ 0.85.1.24: entry "RSA (SHA-1, ssh-rsa)" on the Host keys panel
```

**Does not:** the line does not switch anything off. An algorithm below the
line is still offered and still used when the server supports nothing
better, after the confirmation. **Algorithms below "warn below here":**
**Refuse** (Application > Security > Algorithms, `[KiTTY]
weakcrypto=refuse`, also a Group Policy): entries below the line are not
offered. No common entry above the line: the connection ends. A list with no
entry above the line: no connection attempt. This counts for the MAC list
also when every cipher above the line is an AEAD cipher (AES-GCM,
ChaCha20-Poly1305) that uses no MAC. A host known only by stored keys of
weak types: the host key migration (message box "Migrate host key" in
kitty.exe, or `-migrate-hostkey` in klink, kscp and ksftp) verifies the
server with every stored key it still offers, stores the server's new keys
(every type above the line it lists) after the login, before the first
channel (the order of OpenSSH's host key update). Then it removes the stored
weak keys. Pinned host keys of a saved session, all below the line: the
same migration against the pins, the saved session written, the store
unchanged. **Host key migration from weak stored keys** off (`[KiTTY]
hostkeymigration=no`, also a Group Policy): no migration. No weak host key
ever: Refuse plus the migration off, both enforced by Group Policy.
**Algorithm baseline** (Application > Security > Algorithms, `[KiTTY]
cryptobaseline=yes` with the lists `baselinecipher`, `baselinemac`,
`baselinekex` and `baselinehostkey`, also Group Policies): in every session
an algorithm below the baseline's "warn below here" entry is below the
session's "warn below here" entry, in saved sessions too. The order above the
line stays the session's. Saved session files are not changed. No weak
algorithm ever: Refuse, the baseline on and the migration off, all enforced by
Group Policy. The GSSAPI key exchange methods are outside every list (below).

### Why these algorithms are below the line

The default place of each algorithm follows the IETF documents, NIST and
OpenSSH's own decisions. The quotes are verbatim.

| Algorithm | Default place | Source |
|---|---|---|
| `diffie-hellman-group1-sha1` | below | [RFC 9142](https://www.rfc-editor.org/rfc/rfc9142), section 3.4: "This group1 MODP group with approximately 80 bits of security is too weak to be retained." Table 12: SHOULD NOT |
| `diffie-hellman-group-exchange-sha1` | below | [RFC 9142](https://www.rfc-editor.org/rfc/rfc9142), section 3.4: "The diffie-hellman-group1-sha1 and diffie-hellman-group-exchange-sha1 SHOULD NOT be implemented." |
| `diffie-hellman-group14-sha1` | below | [RFC 9142](https://www.rfc-editor.org/rfc/rfc9142), section 3.4: "MAY be implemented, but should be put at the end of the list". Section 5: "All key exchange methods using the SHA-1 hash are to be considered as deprecated." |
| `rsa1024-sha1` | below | [RFC 9142](https://www.rfc-editor.org/rfc/rfc9142), section 3.3: "This key exchange does NOT meet security requirements. This method MUST NOT be implemented." |
| `rsa2048-sha256` | below | [RFC 9142](https://www.rfc-editor.org/rfc/rfc9142), section 3.3: "This key exchange meets 112-bit minimum security strength. This method MAY be implemented." Section 5: no forward secrecy. [BSI TR-02102-4](https://www.bsi.bund.de/SharedDocs/Downloads/EN/BSI/Publications/TechGuidelines/TG02102/BSI-TR-02102-4.pdf) (2026-01): not in table 2 "Recommended key exchange methods". Version 2023-01: "Increase of the security level to 120 bits" |
| `diffie-hellman-group14-sha256` | below | 2048-bit modulus, 112-bit strength, as `rsa2048-sha256`. [BSI TR-02102-4](https://www.bsi.bund.de/SharedDocs/Downloads/EN/BSI/Publications/TechGuidelines/TG02102/BSI-TR-02102-4.pdf) (2026-01): not in table 2 "Recommended key exchange methods" (groups 15 and 16 are). For group exchange: "The length of the prime number p should be at least 3000 bits" |
| `ssh-rsa` (SHA-1 signature) | below | [RFC 8332](https://www.rfc-editor.org/rfc/rfc8332), section 5.2: "implementations SHOULD start to disable "ssh-rsa" in their default configurations". [OpenSSH 8.8](https://www.openssh.org/txt/release-8.8): chosen-prefix SHA-1 collisions for less than USD 50K ([Leurent, Peyrin 2020](https://eprint.iacr.org/2020/014)) |
| `ssh-dss` (DSA) | below (new sessions) | [FIPS 186-5](https://nvlpubs.nist.gov/nistpubs/FIPS/NIST.FIPS.186-5.pdf), section 4: "This standard no longer approves the DSA for digital signature generation." [OpenSSH 10.0](https://www.openssh.org/txt/release-10.0) removed DSA |
| AES-CBC | below | [CVE-2008-5161](https://www.cve.org/CVERecord?id=CVE-2008-5161): CBC mode "makes it easier for remote attackers to recover certain plaintext data". [OpenSSH 7.6](https://www.openssh.org/txt/release-7.6): "ssh(1): do not offer CBC ciphers by default." BSI TR-02102-4 recommends AES-GCM and AES-CTR only |
| 3DES | below (new sessions) | [NIST SP 800-131A Rev. 2](https://nvlpubs.nist.gov/nistpubs/SpecialPublications/NIST.SP.800-131Ar2.pdf), section 2: "After December 31, 2023, three-key TDEA is disallowed for encryption". 64-bit block: [Sweet32](https://sweet32.info/), CVE-2016-2183. [OpenSSH 7.4](https://www.openssh.org/txt/release-7.4): "64-bit block ciphers are not safe in 2016" |
| Blowfish | below | 64-bit block, as 3DES ([Sweet32](https://sweet32.info/)). [OpenSSH 7.6](https://www.openssh.org/txt/release-7.6) removed it |
| Arcfour | below | [RFC 8758](https://www.rfc-editor.org/rfc/rfc8758), section 2: "Arcfour (and RC4) has known weaknesses [RFC7465] [RFC8429] and MUST NOT be used." |
| single DES | below, off by default | 56-bit key, 64-bit block. [CVE-2016-2183](https://www.cve.org/CVERecord?id=CVE-2016-2183): "The DES and Triple DES ciphers", in SSH among other protocols |
| HMAC-MD5 | below | [RFC 6151](https://www.rfc-editor.org/rfc/rfc6151), section 2: "new protocol designs should not employ HMAC-MD5." [OpenSSH 7.2](https://www.openssh.org/txt/release-7.2) disabled "MD5-based and truncated HMAC algorithms" by default |
| HMAC-SHA1-96 | below | [OpenSSH 7.2](https://www.openssh.org/txt/release-7.2): "MD5-based and truncated HMAC algorithms" disabled by default |
| HMAC-SHA1 | above | [RFC 6668](https://www.rfc-editor.org/rfc/rfc6668), section 4: a security strength of 128 bits, "which are considered acceptable key lengths." Still in OpenSSH's default MAC list. BSI TR-02102-4 no longer recommends it since 2020: the strictest configuration (section 3) puts it below the line |
| ChaCha20-Poly1305, CBC with an `-etm` MAC | above, confirmation without strict key exchange | [CVE-2023-48795](https://www.cve.org/CVERecord?id=CVE-2023-48795) (Terrapin): "an effective attack against SSH's use of ChaCha20-Poly1305 (and CBC with Encrypt-then-MAC)." Strict key exchange stops it |

BSI TR-02102-4 (version 2026-01) lists fewer algorithms than KiTTY++ keeps
above the line: no Curve25519, no post-quantum hybrid, no ChaCha20, no
Ed25519, no `rsa-sha2-*`. Its tables recommend, they do not mark the rest
as weak. The line follows the documents above, not the BSI lists.

### Why this order above the line

Checked on 2026-12-11. Above the "warn below here" entry the order decides what
a server that supports several algorithms gets: in SSH the client's order wins.

- **Key exchange.** ML-KEM-1024 with P-384 first: the NSA's CNSA 2.0
  approves only ML-KEM-1024. OpenSSH 10.6p2 has no ML-KEM-1024. An OpenSSH
  server gets ML-KEM-768 / Curve25519, OpenSSH's own default.
- **Key exchange, post-quantum hybrids before the classical methods.** A
  hybrid stays secure while one of its two parts holds: the post-quantum
  part against a future quantum computer, the classical curve against a
  flaw in the new algorithm. Recorded traffic stays protected against a
  later quantum computer ("store now, decrypt later"). ML-KEM-768 /
  Curve25519 before NTRU Prime / Curve25519: OpenSSH's default since 10.0.
  Upstream PuTTY puts NTRU Prime first.
- **Key exchange, finite-field Diffie-Hellman after ECDH.** Group exchange
  (SHA-256), then groups 18, 17, 16, 15: upstream PuTTY's order. Every
  fixed group above the line has 3072 bits or more (BSI TR-02102-4: at
  least 3000 bits). Group exchange: KiTTY++ prefers at least 3072 bits. A
  server group below 3072 bits counts as group 14 or group 1, both below
  the line.
- **Key exchange, ECDH.** One entry per curve since 0.85.1.24, as
  OpenSSH lists them. Order: Curve448, P-384, P-521, Curve25519, P-256,
  stronger before weaker. Before: one entry, Curve448, Curve25519, P-256,
  P-384, P-521. P-384 to P-256 follow OpenSSH's development version
  (openssh-portable b99a212a, 10.12.2026). OpenSSH 10.6p2 puts Curve25519
  first. Separate entries allow a NIST-only list (FIPS) or a list without
  the NIST curves.
- **Host keys, Ed448 first.** Ed448 has a higher strength than Ed25519,
  about 224 against 128 bits (RFC 7748). OpenSSH 10.6p2 has no Ed448, so an
  OpenSSH server gets the next entry. The order is upstream PuTTY's.
- **Host keys, ML-DSA after Ed448.** Since 0.85.1.24, before: after RSA.
  OpenSSH's development version puts the ML-DSA keys first, ML-DSA-87 +
  P-384 in its default lists since 07.12.2026 (openssh-portable acb35033).
  OpenSSH 10.6p2 puts ML-DSA-44 last.
  - The SSH name of the composite keys comes from a draft
    (draft-ietf-sshm-composite-sigs-01). It changed once: OpenSSH 10.4 and
    10.5 used `ssh-mldsa44-ed25519@openssh.com`. A key stored under a name
    that changes again brings a changed-key warning.
  - An ML-DSA-44 signature has 2420 bytes, against 64 for Ed25519.
- **Host keys, ECDSA.** One entry per curve since 0.85.1.24: ECDSA P-384
  and P-521 before Ed25519, ECDSA P-256 after it. Stronger before weaker,
  as OpenSSH's development version (openssh-portable b99a212a,
  10.12.2026). Before: one entry, P-384, P-521, P-256, after Ed25519. The NSA's CNSA
  1.0 uses P-384 for ECDSA. Its advisory of December 2026 lists curves
  other than P-384 or P-521 as not approved. BSI TR-02102-4 lists all
  three.
- **Host keys, RSA.** RSA (SHA-512) before RSA (SHA-256), one entry each
  since 0.85.1.24: OpenSSH's order. SHA-1 (`ssh-rsa`) below the line (see
  above).
- **Ciphers.** AES-GCM (256-bit first), AES-CTR, ChaCha20-Poly1305.
  - BSI TR-02102-4, table 3, recommends AES-GCM and AES-CTR only.
  - The NSA's CNSA uses AES with 256-bit keys.
  - Terrapin (CVE-2023-48795) affects ChaCha20-Poly1305 and CBC with
    Encrypt-then-MAC on a server without strict key exchange: "AES-GCM
    (RFC5647) is not affected by Terrapin as it does not use the SSH
    sequence numbers" (terrapin-attack.com).
  - ChaCha20 stays above the line: strict key exchange protects it. It is
    OpenSSH's first choice.
  - Without AES acceleration in the processor, AES-GCM is slower than
    ChaCha20.

### Kex panel: key exchange

Connection > SSH > Kex, **Algorithm selection policy:**, session key `KEX`.

| Entry | `KEX` word | Wire names, in offer order | Kind | Standard |
|---|---|---|---|---|
| NTRU Prime / Curve25519 hybrid kex | `ntru-curve25519` | `sntrup761x25519-sha512`, `sntrup761x25519-sha512@openssh.com` | post-quantum hybrid | RFC 9941 |
| ML-KEM-1024 / NIST P-384 hybrid kex | `mlkem1024-nist` | `mlkem1024nistp384-sha384` | post-quantum hybrid | RFC 10042 |
| ML-KEM-768 / Curve25519 hybrid kex | `mlkem-curve25519` | `mlkem768x25519-sha256` | post-quantum hybrid | RFC 10042 |
| ML-KEM-768 / NIST P-256 hybrid kex | `mlkem-nist` | `mlkem768nistp256-sha256` | post-quantum hybrid | RFC 10042 |
| ECDH Curve448 | `ecdh` | `curve448-sha512` | classical | RFC 8731 |
| ECDH NIST P-384 | `ecdh-p384` | `ecdh-sha2-nistp384` | classical | RFC 5656 |
| ECDH NIST P-521 | `ecdh-p521` | `ecdh-sha2-nistp521` | classical | RFC 5656 |
| ECDH Curve25519 | `ecdh-curve25519` | `curve25519-sha256`, `curve25519-sha256@libssh.org` | classical | RFC 8731 |
| ECDH NIST P-256 | `ecdh-p256` | `ecdh-sha2-nistp256` | classical | RFC 5656 |
| Diffie-Hellman group exchange (SHA-256) | `dh-gex-sha1` | `diffie-hellman-group-exchange-sha256` | classical | RFC 9142 |
| Diffie-Hellman group 18 (8192-bit) to group 15 (3072-bit) | `dh-group18-sha512` to `dh-group15-sha512` | `diffie-hellman-group18-sha512` to `diffie-hellman-group15-sha512` | classical | RFC 9142 |
| Diffie-Hellman group 14 (2048-bit, SHA-256) | `dh-group14-sha1` | `diffie-hellman-group14-sha256` | classical | RFC 9142 |
| RSA-based key exchange (2048-bit) | `rsa` | `rsa2048-sha256` | classical | RFC 9142 |
| Diffie-Hellman group exchange (SHA-1) | `dh-gex-legacy-sha1` | `diffie-hellman-group-exchange-sha1` | classical, SHA-1 | RFC 4419 |
| Diffie-Hellman group 14 (2048-bit, SHA-1) | `dh-group14-legacy-sha1` | `diffie-hellman-group14-sha1` | classical, SHA-1 | RFC 4253 |
| RSA-based key exchange (1024-bit, SHA-1) | `rsa1024-sha1` | `rsa1024-sha1` | classical, SHA-1 | RFC 4432 |
| Diffie-Hellman group 1 (1024-bit) | `dh-group1-sha1` | `diffie-hellman-group1-sha1` | classical, weak | RFC 4253 |

The `KEX` words `dh-gex-sha1` and `dh-group14-sha1` keep their old names
but cover the SHA-256 variant only. `ecdh` covers Curve448 only. Up to
0.85.1.23 it covered all five curves. `mlkem-nist` covers ML-KEM-768 / P-256
only. Up to 0.85.1.23 each covered both variants.

The default order: ML-KEM-1024 / NIST P-384, ML-KEM-768 / Curve25519, NTRU
Prime / Curve25519, ML-KEM-768 / NIST P-256, ECDH Curve448, P-384, P-521,
Curve25519, P-256, group exchange
(SHA-256), groups 18, 17, 16, 15, then the line, then group 14 (SHA-256),
RSA-based (2048-bit), group exchange (SHA-1), group 14 (SHA-1), RSA-based
(1024-bit, SHA-1), group 1. A session with the unchanged default list of an
earlier release (PuTTY 0.68 to 0.85, KiTTY++ to 0.85.1.23) gets the
current default order. A changed list keeps its own order. A connection with
group 14 (SHA-256) or RSA-based key exchange above the line of a changed
list: Event Log line "Key exchange <name>: above the "warn below here" entry
in this session, below it in the KiTTY++ default list". The line in every
session: the algorithm baseline (`cryptobaseline`, Group Policy).

Diffie-Hellman group exchange: the server's group below 3072 bits counts as
the fixed group of its size. 2048 to 3071 bits: group 14 (SHA-256). Below
2048 bits: group 1. That entry below the line: the weak-crypto confirmation,
refused with `weakcrypto=refuse`. Request to the server: minimum 1024
bits, preferred at least 3072 bits (was 1024 bits with a 128-bit cipher). It gains the three SHA-1 entries
directly below the line, each directly after its SHA-256 form when that
sits below the line. It gains ML-KEM-1024 / NIST P-384 at the top, or
directly after ML-KEM-768 / NIST P-256 when that sits below the line.
Without the words `ecdh-p384` to `ecdh-p256`: the four curves are added
directly after `ecdh`, in the order above, above or below the line.

**Does:** a post-quantum hybrid is used with every server that supports
one. All five post-quantum wire names count as post-quantum for the
warning.

**Does not:**

- A server that offers only a SHA-1 key exchange gets the confirmation.
  The SHA-1 entries are not removed: a session can move one of them
  above the line for such a server (section 4).
- `mlkem1024nistp384-sha384` is not in OpenSSH. An OpenSSH server uses the
  next common entry.
- No key exchange authenticates the server.

**Attempt GSSAPI key exchange** (session key `AuthGSSAPIKEX`, on by
default) takes effect only when the user holds Kerberos V5 credentials.
Then the GSSAPI methods (`gss-...` names, among them a group 1 SHA-1 form)
are put before the whole list. The "warn below here" entry does not apply to
them. The Kerberos exchange verifies the server instead of the host key: no
host key prompt appears. Its order is fixed. See the manual, Kex panel,
"GSSAPI-based key exchange".

**Warn if Key Exchange is not post-quantum secure** (session key
`SshWarnPreQuantum`, on by default): after the first key exchange with a
classical algorithm, the terminal shows OpenSSH's three-line warning.
klink, kscp and ksftp write it to standard error. It changes nothing in the
negotiation. The full rules and the differences from OpenSSH: the manual,
Kex panel, "Post-quantum key exchange warning".

**Strict key exchange** has no setting. KiTTY++ always offers both
`kex-strict-c` (draft-ietf-sshm-strict-kex) and
`kex-strict-c-v00@openssh.com` in its first KEXINIT. Strict mode is on
when the server offers `kex-strict-s` or `kex-strict-s-v00@openssh.com`.
Without it, a vulnerable cipher and MAC combination (ChaCha20-Poly1305, or
CBC with an `-etm` MAC) leads to a Terminal Window's Event Log line and a
confirmation. klink, kscp and ksftp with `-batch` end the connection. The
confirmation has no setting and no per-host exception: it comes back on
every connection. For an old server without strict key exchange, save a
session with ChaCha20 below the line on the Cipher panel: AES-GCM or
AES-CTR is then used and the connection is not open to the attack. The box
mentions it when this avoids the attack with that server. The manual, Kex
panel, "Strict key exchange and the Terrapin warning".

**Repeat key exchange:** **Max minutes before rekey (0 for no limit)**
(`RekeyTime`, default 60) and **Max data before rekey (0 for no limit)**
(`RekeyBytes`, default `1G`). A rekey renews the session keys. It keeps the
host key algorithm of the first exchange: the server must present the
same host key again. A changed Kex, Cipher or MAC list applied in
Change Settings starts a rekey at once. Do not set the data limit to 0: the
integrity of SSH-2 depends on a rekey before the 32-bit packet sequence
number wraps. The manual, Kex panel, "Repeat key exchange".

### Host keys panel

Connection > SSH > Host keys, **Algorithm selection policy:**, session key
`HostKey`.

| Entry | `HostKey` word | Wire names, in offer order | Standard |
|---|---|---|---|
| Ed25519 | `ed25519` | `ssh-ed25519` | RFC 8709 |
| Ed448 | `ed448` | `ssh-ed448` | RFC 8709 |
| ECDSA P-384 | `ecdsa` | `ecdsa-sha2-nistp384` | RFC 5656 |
| ECDSA P-521 | `ecdsa-p521` | `ecdsa-sha2-nistp521` | RFC 5656 |
| ECDSA P-256 | `ecdsa-p256` | `ecdsa-sha2-nistp256` | RFC 5656 |
| RSA (SHA-512) | `rsa` | `rsa-sha2-512` | RFC 8332 |
| RSA (SHA-256) | `rsa-sha256` | `rsa-sha2-256` | RFC 8332 |
| RSA (SHA-1, ssh-rsa) | `rsa-sha1` | `ssh-rsa` (SHA-1 signature) | RFC 4253 |
| DSA | `dsa` | `ssh-dss` (SHA-1 signature) | RFC 4253 |
| ML-DSA-44 + Ed25519 | `mldsa44-ed25519` | `ssh-mldsa44-ed25519` | draft-ietf-sshm-composite-sigs |
| ML-DSA-87 + ECDSA P-384 | `mldsa87-p384` | `ssh-mldsa87-p384` | draft-ietf-sshm-composite-sigs |
| ML-DSA-44 + Ed25519 (OpenSSH 10.4/10.5) | `mldsa44-ed25519-openssh` | `ssh-mldsa44-ed25519@openssh.com` | OpenSSH 10.4 and 10.5 only |

Each entry also covers its certificate form: `...-cert-v01@openssh.com`
for the classical types, `ssh-mldsa44-ed25519-cert` and
`ssh-mldsa87-p384-cert` for ML-DSA (the OpenSSH 10.6 names, without
`-v01@openssh.com`). The OpenSSH 10.4/10.5 entry covers
`ssh-mldsa44-ed25519-cert-v01@openssh.com`, the name of those releases.
Long-term-support distributions keep 10.4 and 10.5. A CA key of those
releases (`ssh-mldsa44-ed25519@openssh.com`) is accepted too.

Ed448 keys are standard: `ssh-ed448`, RFC 8709. Their certificate is
named `ssh-ed448-cert` in the IETF draft "SSH Certificate Format"
(draft-ietf-sshm-cert, not yet an RFC), the name CycloneSSH uses. The
AsyncSSH library (Python) uses `ssh-ed448-cert-v01@openssh.com` for the
same format. That name ends in `@openssh.com` but is not OpenSSH's, as
OpenSSH has no Ed448. KiTTY++ accepts both names. The tests check Ed448
certificates against AsyncSSH (section 6).

The certificate forms are offered only when a CA of
the CA store covers the host by its **Valid hosts**. The default order:
Ed448, ML-DSA-44 + Ed25519, ML-DSA-87 + ECDSA P-384, ML-DSA-44 + Ed25519
(OpenSSH 10.4/10.5), ECDSA P-384, ECDSA P-521, Ed25519, ECDSA P-256, RSA
(SHA-512), RSA (SHA-256), then the line, then RSA (SHA-1, ssh-rsa), DSA.
Was (0.85.1.23): Ed448, Ed25519, ECDSA, RSA, then the line. A saved
session keeps its order:
- 0.85.1.23 or older: DSA stays where it is (above the line by default).
  RSA (SHA-1, ssh-rsa) is added directly below the line, or directly after
  RSA (SHA-256) when RSA sits below the line. The three ML-DSA entries are
  added directly above the line.
- Without the words `ecdsa-p521` and `ecdsa-p256`: ECDSA P-521, then ECDSA
  P-256, are added directly after `ecdsa`, above or below the line.
- Without the word `rsa-sha256`: RSA (SHA-256) is added directly after
  `rsa`, above or below the line.
- The words `ecdsa` and `rsa` keep their names. `ecdsa` covers P-384
  only, `rsa` covers `rsa-sha2-512` only. Up to 0.85.1.23 `ecdsa` covered
  all three curves, `rsa` both SHA-2 signatures.

A server whose Ed25519, ECDSA or RSA key is stored keeps using that key
(**Prefer algorithms for which a host key is known**). A new server that
offers an ML-DSA key and a classical key is checked against its ML-DSA
key. A server that
offers only an ML-DSA host key connects with the usual new-key prompt
(0.85.1.23: "Couldn't agree a host key algorithm"). The host key proves
the server's identity at the time of the connection. Recorded traffic is
protected by the key exchange (ML-KEM), not by the host key. Each name
of a key is a key of its own in the store: a server that moves from
OpenSSH 10.5 to 10.6 shows the new-key prompt once.

**Does:** the type decides which host key the server must prove.
**Prefer algorithms for which a host key is known** (`PreferKnownHostKeys`,
on by default) moves the types with a stored key for this host to the top,
so a known server is checked against its stored key.

**Does not:**

- A server that offers only `ssh-rsa` gets the confirmation.
- In a session saved by 0.85.1.23 or older, `ssh-dss` stays above the
  line until DSA is moved below it.
- With **Prefer algorithms for which a host key is known** on, the order
  of the KEXINIT shows a listener which key types are stored for the host.
  Off, the list order alone decides, at the cost of a new key prompt when
  the server's preferred type differs from the stored one.
- The type list does not verify anything: the check against the store, the
  manual host keys or a CA does.

**Manually configure host keys for this connection**, **Host keys or
fingerprints to accept:** (session key `SSHManualHostKeys`, on the command
line `-hostkey`). A SHA256 fingerprint, an MD5 fingerprint or an OpenSSH
public key. **Does:** when the list holds an entry, the server's key must be
one of them. The host key store is neither read nor written. **Does not:**
an MD5 fingerprint is weaker than SHA256. Prefer SHA256. The manual, Host
Keys panel, "Manually configuring host keys".

**Configure host CAs** (the CA store of the installation: Application >
Security > Certificate Authorities). A CA record holds the CA's public key
and **Valid hosts**, an expression of host name patterns and ports.
**Does:** a host certificate signed by that CA, valid now, for a host name
that **Valid hosts** admits, is accepted without a prompt. RSA CA
signatures accept SHA-256 and SHA-512 by default. **Does not:** a CA with
`*` in **Valid hosts** can pose as any server: keep it to the domains the
CA is responsible for. A certificate without names is valid for no host,
as in OpenSSH 10.3 and later, unless **Accept certificates without names** is
ticked for that CA. The manual, Host Keys panel, "Configuring KiTTY++ to
accept host certificates".
The CA side: [SSH-CERTIFICATES.md](SSH-CERTIFICATES.md).

**Accept new host keys** (session key `AcceptNewHostKeys`, off by default.
For one run: `-accept-new`. For every session: `[KiTTY]
autostoresshkey=yes`.) **Does:** an unknown host key is stored without the
prompt and recorded in the Terminal Window's Event Log,
as OpenSSH's `accept-new`.
**Does not:** it does not verify the first connection: that is trust on
first use. A changed key is never accepted this way. A new key type for a
host that already has a stored key of another type still requires the
prompt.

**Scan/Edit**, **Pin** and the Host Keys panel (Application > Security >
Host Keys). **Does:** queries the server for its keys before any login and
compares them with the store. **Pin** puts the SHA256 fingerprints into the
session's manual host keys. **Verify** repeats the check for stored keys.
**Does not:** a scan reads what the network delivers now. A scan through
an attacker shows the attacker's key. Compare a new fingerprint with one
from the server's console or its administrator.

**Host key update** (Application > Security > Host Keys > Settings).
**Host key update after login (UpdateHostKeys):** `[KiTTY] updatehostkeys`,
`yes` (default, as OpenSSH), `askremove` (a removal waits for a Yes), `ask`
or `no`. **Keys per type and host:** `[KiTTY]
hostkeyspertype`, 1 to 32, default 2. **Does:** after the login an OpenSSH
server lists all its host keys. KiTTY++ stores a new key only after the
server signed it for this connection. It removes a stored key the server
no longer offers. This lets a server rotate its key without a changed-key
warning. **Does not:** it runs only when the connection was verified by the
store (not for Connect Once, a manual host key, a certificate or
`readonly=yes`). The Event Log then shows the reason. A DSA key and a key
of a type below the "warn below here" entry are neither stored nor removed
this way. The manual, Host Keys panel, "Host key update".

**Read-only store** (`[KiTTY] readonly=yes`, also a Group Policy). No
program writes to the settings store: a new host key is accepted for one
connection only. The host key update does not run.

**Old RSA host key value** (registry store: the value under the bare host
name, from releases before the key type in the name). Read only when no
current `rsa` key exists for the host. **Does:** converted only in its
valid form, two groups of hex digits, each a non-zero multiple of 4 long.
**Does not:** a malformed value is not converted: the host counts as
unknown.

### Cipher panel

Connection > SSH > Cipher, **Encryption cipher selection policy:**,
session key `Cipher`.

| Entry | `Cipher` word | Wire names, in offer order |
|---|---|---|
| AES-CTR (SSH-2 only) | `aes` | `aes256-ctr`, `aes192-ctr`, `aes128-ctr` |
| ChaCha20 (SSH-2 only) | `chacha20` | `chacha20-poly1305@openssh.com` |
| AES-GCM (SSH-2 only) | `aesgcm` | `aes128-gcm@openssh.com`, `aes256-gcm@openssh.com` |
| AES-CBC (SSH-2 only) | `aes-cbc` | `aes256-cbc`, `rijndael-cbc@lysator.liu.se`, `aes192-cbc`, `aes128-cbc` |
| 3DES | `3des` | `3des-ctr`, `3des-cbc` |
| Blowfish | `blowfish` | `blowfish-ctr`, `blowfish-cbc` |
| Arcfour (SSH-2 only) | `arcfour` | `arcfour256`, `arcfour128` |
| DES | `des` | `des-cbc`, `des-cbc@ssh.com` (only with **Enable legacy use of single-DES in SSH-2**, `SSH2DES`, off by default) |

The default order: AES-GCM (256-bit, then 128-bit), AES-CTR, ChaCha20,
then the line, then AES-CBC, 3DES, DES, Blowfish, Arcfour. A session saved
by 0.85.1.23 or older keeps its own order, with 3DES where it is (above the
line by default). It gains
AES-CBC directly below the line, or directly after AES-CTR when that sits
below the line.

**Does:** the cipher is negotiated for each direction.

**Does not:**

- A server that offers only CBC ciphers gets the confirmation.
- In a session saved by 0.85.1.23 or older, 3DES stays above the line
  until it is moved below it.
- The cipher does not decide the security of the session keys: the key
  exchange does.

### MAC list

Connection > SSH > Cipher, **Integrity check (MAC) selection policy:**, session key `MAC`
(since 0.85.1.24). The default order: HMAC-SHA2-256, HMAC-SHA2-512,
HMAC-SHA1, then the line, then HMAC-SHA1-96, HMAC-MD5. KiTTY++ offers
the `-etm@openssh.com` forms of the entries above the line first, then
their plain forms, then the same for the entries below the line, as
OpenSSH orders them. A server that the version string identifies as one
with the old HMAC key bug gets upstream's fixed list instead:
`hmac-sha1`, `hmac-sha1-96` and `hmac-md5` in their buggy form (the
manual, Bugs panel, "Miscomputes SSH-2 HMAC keys").

**Why `-etm` first:** with an `-etm@openssh.com` (encrypt-then-MAC) MAC,
the MAC covers the encrypted packet, including its length. The receiver
checks it before it decrypts. With the plain forms (encrypt-and-MAC), the
MAC covers the plaintext. The receiver decrypts the packet length before
any check. With CBC ciphers, that allowed plaintext recovery (Albrecht,
Paterson, Watson, IEEE S&P 2009). Encrypt-then-MAC is the composition
proven secure in general (Bellare, Namprempre, ASIACRYPT 2000). Limit:
with CBC, `-etm` is open to Terrapin without strict key exchange (see
above).

**Does:** a MAC protects the packets of AES-CTR, AES-CBC and the other
non-AEAD ciphers against changes. AES-GCM and ChaCha20-Poly1305 bring their
own authentication: the MAC list does not apply to them.

**Does not:** a MAC below the line is still used after the
confirmation when the server supports nothing better. With AES-GCM or
ChaCha20-Poly1305 the MAC list plays no part, so no MAC confirmation
appears. `umac-64` and `umac-128` are not offered.

### Auth panel and Credentials

Connection > SSH > Auth.

- **Attempt authentication using kageant** (`TryAgent`, on by default):
  the keys kageant holds are offered.
- **Disconnect if authentication succeeds trivially** (`SshNoTrivialAuth`,
  off by default): ends the connection when a server lets the user in
  without a password, signature or token. **Does:** stops a malicious
  server that skips authentication to show a fake passphrase prompt.
  **Does not:** works only where every server requires real
  authentication. A public server or a gateway to a legacy login breaks.
- **Allow agent forwarding** (`AgentFwd`, off by default): the server may
  open agent connections back to kageant. See "Agent" below.
- **Bypass authentication entirely** (`SshNoAuth`, off by default) and
  **Allow attempted changes of username in SSH-2** (`ChangeUsername`, off
  by default): leave both off.

Connection > SSH > Auth > Credentials:

- **Private key file for authentication** selects one key file (or a
  `.pub` file as the selector of an agent key).
- **Certificate to use with the private key** adds a user certificate
  from a CA the server trusts. **Does:** the server accepts the key
  without an `authorized_keys` entry, until the certificate expires.
  **Does not:** it does not replace the key's protection: whoever holds
  the key file and the certificate logs in. See
  [SSH-CERTIFICATES.md](SSH-CERTIFICATES.md).
- **Record fingerprint of the key file** fills **Pinned key fingerprint
  (empty = no check):**. **Does:** every connection checks the key file
  against the fingerprint before it offers the key or prompts for its
  passphrase. A replaced file is refused. **Does not:** it pins the key,
  not a certificate: a renewed certificate passes.
- A PPK file in version 1, or an encrypted PPK in version 2 (SHA-1
  passphrase derivation), is reported before the connection. Version 3,
  kittygen's default, uses Argon2id. Since 0.85.1.24 kittygen saves with
  64 MiB of memory (the memory size of RFC 9106's second recommended
  setting: the first, 2 GiB, cannot be allocated in a 32-bit process and
  costs 2 GiB at each key unlock. A higher value set by hand: at most
  1572864 KiB (1.5 GiB) for 32-bit KiTTY++ programs. Above it, the 32-bit
  kittygen and kittygen-cli refuse to save, the 64-bit ones warn) and
  about 500 ms per passphrase guess, before with 8 MiB and
  about 100 ms. Keys protected by Windows Hello keep 8 MiB and 100 ms:
  their passphrase is a random secret. Load the file into kittygen and
  save it again to convert it or to raise its parameters.

User key types:

| Type | Signature on the wire | Notes |
|---|---|---|
| Ed25519 | `ssh-ed25519` | secure. Not on BSI's SSH list or in the NSA's CNSA suites |
| Ed448 | `ssh-ed448` | not supported by OpenSSH 10.6 |
| ECDSA | `ecdsa-sha2-nistp256/384/521` | use P-384 or P-521 (kittygen's default type: P-384) |
| RSA | `rsa-sha2-512`, `rsa-sha2-256`, `ssh-rsa` | 3072 bits or more (kittygen's default: 3072, warning below 3072). See below |
| DSA | `ssh-dss` | SHA-1 signature: do not use |
| FIDO | `sk-ssh-ed25519@openssh.com`, `sk-ecdsa-sha2-nistp256@openssh.com`, `sk-ecdsa-sha2-nistp384@openssh.com` | through kageant or the key file (kitty.exe, klink, kscp, ksftp), Windows 10 1903 or later. P-384: a device with ES384, a server with an OpenSSH after 10.6p2 (the current release) |
| ML-DSA-44 + Ed25519 | `ssh-mldsa44-ed25519` | post-quantum and classical signature together (OpenSSH 10.6). Since 0.85.1.24: generate in kittygen, import from OpenSSH, login. See [MLDSA.md](MLDSA.md) |
| ML-DSA-87 + ECDSA P-384 | `ssh-mldsa87-p384` | the same with ML-DSA-87. Not in OpenSSH 10.6p2 (the current release), in OpenSSH's development version |

An RSA key signs with `rsa-sha2-512`, else `rsa-sha2-256`, when the
server lists it in `server-sig-algs` (RFC 8308). A server that sends no
such list gets an `ssh-rsa` signature with SHA-1, without a warning. A
FIDO key keeps its secret on the device. Each login needs the touch, plus
the PIN for a key made with `verify-required`. See
[FIDO-KEYS.md](FIDO-KEYS.md).

Over Remote Desktop, Windows forwards security key requests and Windows
Hello prompts to the client PC (WebAuthn redirection, Windows 11 or Windows
Server 2022 or later on the remote PC). The security key stays at the
client. Windows Hello verifies at the client.
See [FEATURES.md](../FEATURES.md#kageant-fido-security-keys).

### Which user key type: sources and choices

Checked on 2026-12-05. The sources below change: read their current
versions.

What the sources state:

| Source | RSA | Elliptic curves | Post-quantum signatures | Time frame |
|---|---|---|---|---|
| NIST SP 800-57 Part 1 Rev. 5 (2020), tables 2 and 4 | 2048 bits: 112-bit security. 3072 bits: 128-bit | P-256: 128-bit | - | 112-bit: acceptable through 2030, disallowed for new signatures from 2031 |
| NIST IR 8547 (final, October 2026), table 2 | every size | ECDSA on every curve, EdDSA | ML-DSA (FIPS 204), SLH-DSA (FIPS 205). Dual signatures accepted "when suitably combined with a NIST-approved scheme" (section 3.2) | RSA, ECDSA, EdDSA: deprecated after 2030, disallowed after 2035, whatever the key size. This replaces the 2031 date of SP 800-57 for signatures |
| BSI TR-02102-1 (version 2026-01) | at least 3000 bits (table 1.2, section 5.3.1) | at least 250 bits | only in a hybrid with a classical signature. Only ML-DSA-65 or ML-DSA-87, hedged (section 5.3.4, table 5.7). ML-DSA-44 is not recommended | classical signatures until the end of 2035 (section 2.1). DSA until 2029 |
| BSI TR-02102-4, SSH (version 2026-01), table 5 | `rsa-sha2-*` is not on the list | `ecdsa-sha2-nistp256/384/521` until "2032+" | none yet: BSI intends to recommend hybrids "as soon as suitable standards have been adopted" | `pgp-sign-dss` until 2029. `ssh-ed25519` is not on the list |
| NSA advisory "Immediate Actions to Push Toward Post-Quantum" (December 2026), appendix tables I and II | at least 3072 bits (CNSA 1.0) | ECDSA and ECDH on P-384 (table II). Section 1 lists EdDSA and curves other than P-384 or P-521 as not approved | ML-DSA-87 only (CNSA 2.0, table I) | CNSA 1.0 as an interim step where CNSA 2.0 is not yet possible |
| draft-ietf-sshm-composite-sigs-01 (November 2026) | - | - | only `ssh-mldsa44-ed25519` and `ssh-mldsa87-p384`. No type with ML-DSA-65 | a draft, not an RFC |

Further sources for the curve choice:

- Chrome Root Program, December 2026: Chrome intends to stop trusting
  certificate authority keys on ECDSA P-256 from March 15, 2027. The
  announcement cites no attack.
- FIDO: CTAP 2.3 requires no algorithm, except ES256 (P-256) for the U2F
  fallback (section 10.2). U2F keys support P-256 only. WebAuthn Level 3
  (section 5.4) recommends EdDSA, ES256 and RS256. RFC 9964 assigns COSE
  identifiers to ML-DSA.
- OpenSSH 10.6p2: FIDO key types only for Ed25519 and ECDSA P-256.
  OpenSSH's development version adds ECDSA P-384
  (`sk-ecdsa-sha2-nistp384@openssh.com`). RSA
  default 3072 bits since 8.0. ssh-keygen made DSA keys of 1024 bits only.
  DSA removed in 10.0.

kittygen's choices and their basis:

| Choice | Basis |
|---|---|
| Default type: ECDSA P-384 (was Ed25519) | OpenSSH's development version made it the default of ssh-keygen. On BSI's SSH list (TR-02102-4). The NSA allows only P-384 and P-521 for ECDSA. OpenSSH supports it since 5.7 |
| Most secure: ML-DSA-87 + ECDSA P-384 | a hybrid as BSI requires, ML-DSA at NIST category 5, the only ML-DSA set of CNSA 2.0, P-384 as the NSA requires. OpenSSH 10.6p2 has no such key type |
| Post-quantum with OpenSSH: ML-DSA-44 + Ed25519 | the only post-quantum user key OpenSSH 10.6 accepts. ML-DSA-44 is NIST category 2: FIPS 204 allows it, BSI does not recommend it |
| ECDSA default: P-384 (was P-256) | Chrome and the NSA above. BSI lists P-256, P-384 and P-521 |
| RSA default: 3072 bits (was 2048) | the 128-bit level of SP 800-57. OpenSSH's default since 8.0 |
| RSA warning below 3072 bits (was 2048) | the NSA's minimum (CNSA 1.0). BSI requires 3000. NIST allows 2048 bits until the end of 2030 |
| No default of 4096 bits | NIST IR 8547 gives every RSA size the same end dates. 4096 bits cost generation time and signature size without a later end date |
| DSA marked "deprecated" | the SSH signature is SHA-1 with a 160-bit q at every key size: about 80-bit security. OpenSSH removed DSA in 10.0. BSI: until 2029 |
| SSH-1 marked "INSECURE" | the SSH-1 protocol itself is not secure, whatever the key |
| No ML-DSA-65 | no SSH key type uses it |
| Prime generation: probable primes, no strong primes (unchanged defaults) | a probable prime is composite with a chance below 2^-80 (`keygen/prime.c`). The Miller-Rabin test hides its intermediate results from timing (`keygen/millerrabin.c`). The proven-prime method uses code that is not constant-time (`keygen/mpunsafe.h`). Strong primes add no protection to random primes of these sizes (Rivest, Silverman 2001) |

Limits in practice:

- Post-quantum user keys: KiTTY++ is tested against OpenSSH 10.6p2 only
  (`ssh-mldsa44-ed25519`). OpenSSH 10.4 and 10.5 use the older name
  `ssh-mldsa44-ed25519@openssh.com`. Older servers accept no post-quantum
  user key. OpenSSH 10.6p2, the current release, has no
  `ssh-mldsa87-p384`. OpenSSH's development version has it in its default
  lists since 07.12.2026 (openssh-portable acb35033). Before that commit:
  only with `PubkeyAcceptedAlgorithms +ssh-mldsa87-p384`.
- Under BSI TR-02102-4, only ECDSA keys on the NIST curves qualify for SSH
  today. Ed25519 and `rsa-sha2` keys work with nearly every server but are
  not on that list.
- No post-quantum SSH signature is an RFC yet.
- FIDO keys: OpenSSH 10.6p2 supports only Ed25519 and P-256. P-384
  (`ecdsa384-sk`) needs a device with ES384 and a server with an OpenSSH
  after 10.6p2, the current release. Many security keys offer only P-256
  for FIDO.
- Every classical key ends with the classical signatures: NIST disallows
  them after 2035, BSI recommends them until the end of 2035. A larger key
  does not move that date. A signature is checked at login only: a
  quantum computer threatens logins from the day it exists, not logins
  recorded today.

### GSSAPI panel

Connection > SSH > Auth > GSSAPI. **Attempt GSSAPI authentication
(SSH-2 only)** (`AuthGSSAPI`, on by default), **Attempt GSSAPI key exchange**
(`AuthGSSAPIKEX`, on by default), **Allow GSSAPI credential delegation**
(`GssapiFwd`, off by default). These matter only on a machine with Kerberos
V5 credentials. Delegation hands the server a ticket that acts as the user
elsewhere: enable it only for a server that needs it. The manual, GSSAPI
panel.

### Agent: kageant and the client side

**Which program serves the agent.** Application > Security, **Warn when an
unverified agent serves the keys** (`[KiTTY] verifyagent`). **Does:** a
signed KiTTY++ checks the program behind the agent pipe before the first
request and again when another program answers. It warns when that program
is not a signed build it recognises, or when it cannot check the program.
**Does not:** the warning does not stop the agent: klink, kscp and ksftp
write it to standard error ("It sees every key of this connection and can
sign with them"). Windows XP cannot verify a SHA-256 signature: the release's
integrity stamp decides there.

**Trusted Agents** (Application > Security > Trusted Agents, HKLM and the
policy keys only). Foreign agents an administrator accepts without the
warning, identified by signer, issuing CA and the program's
`OriginalFilename`, or by SHA-256 for an unsigned program. The user's own
store is never read for this list. Each entry has roles. `agent`: accepted
as the agent by kitty.exe, klink, kscp and ksftp, accepted as a forwarding
target by kageant. `client`: served by kageant under
`pipeclients=trusted`.

**Agent pipes only:** **Agent over window messages (Pageant before 0.75)**
(`[KiTTY]
agentwmcopydata`, on by default). Off, the terminal, klink, kscp and ksftp
use agent pipes only. A window message carries no reliable identity of the
program that sent it. **Busy agent pipe: wait up to, in seconds (0 =
no wait):** (`[KiTTY] agentpipewait`, default 5): a request never falls
back to window messages when a pipe exists.

**kageant confirmation.** **Require confirmation for every key use** in the
tray menu, `[Agent] askconfirmation=yes|auto|no` (default `auto`: only keys
whose comment contains `confirmation`), or **Confirm each use** per key,
also with Windows Hello. **Does:** each signature needs a click (or Hello),
which shows the destination on a bound connection. **Does not:** with
`no`, the per-key prompts are silent too, except a key set to Windows
Hello.

**Session binding and destination rules.** kitty.exe, klink, kscp and ksftp
bind their agent connection to the server's host key
(`session-bind@openssh.com`). kageant verifies the server's signature. A
key restricted to destinations (Key details > Restrict..., or `ssh-add -h`)
signs only on a connection bound to one of its servers. **Does:** a
forwarded agent on a compromised server cannot use such a key for a server
outside its rules. **Does not:** a binding signed with SHA-1 (`ssh-rsa`,
`ssh-dss`) is refused, so a restricted key is not used there. A client
without session-bind (PuTTY, OpenSSH before 8.9) gets no signature from a
restricted key. A host name the client sends is shown for orientation only:
the host key fingerprint is the verified part. The manual, kageant chapter,
"Restricting a key to destinations".

**A failed binding.** A connection with one failed `session-bind` (a bad
signature, a session id of 0 or more than 64 bytes) gets no signature from
a restricted key for the rest of the connection, also after a later
binding that succeeds. Bindings recorded before the failure are kept, not
used.

**known_hosts as a host-key source** (kageant Settings, **Read the OpenSSH
known_hosts file**, `[Agent] readknownhosts`, Group Policy `ReadKnownHosts`,
default off: the file is never opened). Destinations "Checked at each
login" also accept the host keys of `%USERPROFILE%\.ssh\known_hosts`, plain
and `@cert-authority` lines. **Does:** a key on a `@revoked` line is left
out for every host, also where the same key stands on a plain line. Each
key left out: agent log event 142 `knownhosts-revoked` (Warning) with the
host, the fingerprint and the file. **Does not:** KiTTY++ never writes
known_hosts.

**Agent forwarding to the server** (session setting **Allow agent
forwarding**). kageant knows a forwarded request by the binding marked for
forwarding. **Block changes through agent forwarding (add, remove, lock)**
(`[Agent] blockforwardedchanges=yes`, the default) refuses changes from a
forwarded connection. A server that announces `agent-forward` in its
EXT_INFO gets the request under the RFC 9987 name `agent-req`. Other
servers get OpenSSH's older name `auth-agent-req@openssh.com`. Agent
channels are accepted as `agent-connect` and `auth-agent@openssh.com`,
both only while forwarding is on for the session. The manual, kageant
chapter, "Using agent forwarding" and "Security considerations".

**kageant forwarding to other agents** is a different feature: kageant
passes requests for keys it does not hold to other agents on the same PC
(`[Agent] forwardtargetN`, 8 targets at most). **Does:** by default a
target is used only while a KiTTY++ program or a Trusted Agents entry with
the role `agent` holds its pipe or window. Every other holder gets no
request: agent log event 164 `forward-target` refused, reason
`not-trusted`. kageant's confirmation and destination rules apply before
a request goes on. Pipe targets get the client's session-binds first (not
after an RSA host key). Tested targets: KeeAgent, gpg-agent, the Windows
OpenSSH agent, Bitwarden. **Does not:** `forwardholders=any` (Group Policy
or machine key) serves every holder, with event 164 `served not-trusted`
per request. Windows XP cannot identify a pipe's program: forwarding stays
off there. Setup per agent: [AGENT-FORWARDING.md](AGENT-FORWARDING.md).

**Clients of kageant.** `pipeclients=trusted` (Group Policy or machine key
only) makes kageant serve KiTTY++'s programs and the trusted clients only.
Every other program stops working with kageant, Windows' own `ssh.exe`
included until it has an entry. See [GROUP-POLICY.md](GROUP-POLICY.md),
"kageant's pipe clients".

**Connection limits.** kageant: at most 4096 open connections from all
clients, the packet buffer sized by the message. Agent channels a server
opens to kitty.exe, klink, kscp or ksftp (`auth-agent@openssh.com`,
`agent-connect`): at most 1024 open per process. Above a limit the
connection or channel is refused, one Event Log line per run of refusals.
kageant forwarding: 8 worker threads, at most 256 jobs waiting. Key lists
with the same targets and session-binds share one query (at most 1024).
Above these limits a request is answered without the targets: event 164,
reason `busy`.

### Process hardening

**Restrict access to KiTTY++ processes (restrictacl)** (Application >
Security > Hardening, `[KiTTY] restrictacl=yes`, `-restrict-acl`). Other
processes of the same user can no longer open kitty.exe or kageant, for
example to read session passwords or loaded keys from their memory. The
restriction also blocks same-user tools such as screen readers.
KiTTY++ ends instead of running unprotected when the ACL cannot be set.
kittygen reads only the command-line switch.

### Links and helper programs

**ssh:// links.** A user name with a percent-encoded control character
(`%1B`, below 0x20, 0x7F) is ignored: the session's user name or the
prompt applies. kitty.exe writes the notable Event Log line "ssh:// link:
user name ignored: control character". klink writes the same line to
standard error.

**WinSCP and FileZilla** (`WinSCPPath`, `FileZillaPath`). These helpers
receive the session's login and password. **Does:** the first start of a
program shows a confirmation with the file and its signer. Yes remembers
the signer for this path (an update with a valid signature of the same
signer starts without a confirmation), or the SHA-256 of an unsigned
program. A broken signature is refused. **Does not:** a program another
signer signed needs a new confirmation.

**Programs kageant starts** (tray session launch, Key List **New key**). A
signed kageant starts kitty.exe and kittygen.exe only when the publisher
signed them too. Other files are refused. Another version of a signed file
shows a warning with No as the default.


## 3. The strictest configuration

### The settings

Per session, best in Default Settings before sessions are created:

| Panel | Setting | Value |
|---|---|---|
| Connection > SSH | SSH protocol version | 2 |
| Kex | Algorithm selection policy | ML-KEM-1024 / NIST P-384, ML-KEM-768 / Curve25519, NTRU Prime / Curve25519, ML-KEM-768 / NIST P-256, the five ECDH entries, `-- warn below here --`, then the rest |
| Kex | Warn if Key Exchange is not post-quantum secure | on |
| Kex | Attempt GSSAPI key exchange | off, unless Kerberos is in use |
| Kex | Max minutes / Max data before rekey | 60 / `1G` (the defaults), never 0 |
| Host keys | Algorithm selection policy | Ed25519, Ed448, ECDSA P-384, ECDSA P-521, ECDSA P-256, RSA (SHA-512), RSA (SHA-256), `-- warn below here --`, RSA (SHA-1, ssh-rsa), DSA |
| Host keys | Accept new host keys | off |
| Host keys | Manual host keys or host CA | one of the two for every server whose key is known in advance |
| Cipher | Encryption cipher selection policy | AES-GCM, ChaCha20, AES-CTR, `-- warn below here --`, AES-CBC, 3DES, Blowfish, Arcfour, DES |
| Cipher | Integrity check (MAC) selection policy | HMAC-SHA2-256, HMAC-SHA2-512, `-- warn below here --`, HMAC-SHA1, HMAC-SHA1-96, HMAC-MD5 |
| Cipher | Enable legacy use of single-DES in SSH-2 | off |
| Auth | Disconnect if authentication succeeds trivially | on |
| Auth | Allow agent forwarding | off, on only for the session that needs it |
| GSSAPI | Allow GSSAPI credential delegation | off |
| Credentials | Record fingerprint of the key file | on, for a key file |

For the whole installation:

- `[KiTTY] autostoresshkey=no` (the default) and `updatehostkeys=yes` (the
  default) or `ask`.
- `[KiTTY] restrictacl=yes`.
- `[KiTTY] verifyagent` on, `agentwmcopydata=no`.
- kageant: Ed25519 or FIDO keys, **Confirm each use** or destination rules
  for keys that reach servers outside the same administration,
  `blockforwardedchanges=yes`.
- `pipeclients=trusted` where every client of kageant is known.
- Key files in PPK version 3 with a passphrase, or Windows Hello protection.

### What it costs

- **Old servers:** a server without curve25519 or ECDH key exchange, with
  only DSA host keys, or with only 3DES gets the weak-crypto prompt in
  kitty.exe. klink, kscp and ksftp with `-batch` stop with "Cannot confirm a
  weak crypto primitive in batch mode". Section 4 shows how to allow one
  such server.
- **Classical servers:** the post-quantum warning appears on every
  connection to a server without a post-quantum hybrid. It does not stop
  the connection.
- **ChaCha20:** a server without strict key exchange that supports
  ChaCha20 gets the Terrapin confirmation when ChaCha20 comes first. With
  `-batch` the connection ends. AES-GCM first (the default since
  0.85.1.24) avoids that prompt with such servers, or a session for the
  one server with ChaCha20 below the line.
- **HMAC-SHA1 below the line:** a server with only SHA-1 MACs (OpenSSH
  before 5.9) gets the confirmation when the cipher is AES-CTR or
  AES-CBC.
- **Sessions saved by 0.85.1.23 or older:** they keep 3DES and DSA
  above the line until the lists are changed. Section 2 lists what a
  saved session gains on its own.
- **Trivial authentication:** servers that let users in without
  authentication break.

### Enforcing it

Group Policy cannot set per-session settings: the algorithm lists, the
post-quantum warning and the Auth settings stay in each session
([GROUP-POLICY.md](GROUP-POLICY.md), "How policies apply"). The policy
`weakcrypto` = `refuse` (below) still makes the "warn below here" entry
binding: an algorithm below it can no longer be accepted. An administrator
provisions the lists themselves:

- Default Settings with the lists above, before users create sessions.
- `[KiTTY] inheritdefaultsettings=yes`: a session that leaves a setting out
  takes it from Default Settings. A session saved with its own lists keeps
  them.
- Session files distributed with the lists, with `readonly=yes`: users
  can still change a setting for the running process, but nothing is
  saved.

Group Policy enforces the global settings
(`Software\Policies\kapper.net\KiTTY++`):

| Value | Setting |
|---|---|
| `restrictacl` = `yes` | process ACL |
| `readonly` = `yes` | read-only settings store, no host key stored |
| `agentwmcopydata` = `no` | agent pipes only |
| `weakcrypto` = `refuse` | entries below the "warn below here" entry are not offered. No common entry above the line, or open to the Terrapin attack: the connection ends instead of the confirmation |
| `hostkeymigration` = `no` | no host key migration from stored keys below the "warn below here" entry: no "Migrate host key" message box, `-migrate-hostkey` ends the connection |
| `cryptobaseline` = `yes`, `baselinecipher`, `baselinemac`, `baselinekex`, `baselinehostkey` | the algorithm baseline: an algorithm below its "warn below here" entry is below the "warn below here" entry in every session |
| `agentpipewait` | busy pipe wait |
| `pipeclients` = `trusted`, subkey `TrustedAgents` | kageant serves known programs only |
| `ConfirmKeyUse`, `HelloConfirm`, `BlockForwardedChanges`, `AllowWmCopyData` | kageant |

A global setting outside the template is enforced as a `REG_SZ` value under
its `kitty.ini` name in the same key ([GROUP-POLICY.md](GROUP-POLICY.md),
"How policies apply"). For SSH security these are `verifyagent`,
`autostoresshkey`, `updatehostkeys` and `hostkeyspertype`: kitty.exe and
klink, kscp and ksftp read each of them from the policy key first.


## 4. Old servers without weaker defaults

An old server (an embedded device, a switch, an old distribution) often
supports only `diffie-hellman-group1-sha1` or `group14-sha1`, `ssh-rsa` or
`ssh-dss` host keys and CBC ciphers. Since 0.85.1.24 the SHA-1 key
exchanges, `ssh-rsa` and AES-CBC are below the line by default, in saved
sessions too. A device that connected without a question with 0.85.1.23
can stop at the confirmation now. Its `-batch` scripts stop too.

**kitty.exe:** the connection stops at the weak-crypto prompt for each
algorithm below the line. Accept it once, for this connection. Nothing is
stored. The next connection prompts again. For an algorithm split off
into an entry of its own in 0.85.1.24, the Terminal Window's Event Log
shows the entry and its panel (section 2).

**klink, kscp, ksftp:** without `-batch` the same prompt appears on the
console. With `-batch` the connection ends. Standard error shows the
same entry line as the Event Log.

**One old device, defaults unchanged:** save a session for that device
alone. Move exactly the algorithms it needs above the line in that session
(for example Diffie-Hellman group 14 (2048-bit, SHA-1) on the Kex panel,
RSA (SHA-1, ssh-rsa) on the Host keys panel). Every other session keeps
its lists. Scripts use the session:

```
klink -batch -load "switch-floor3" show version
```

Add the device's host key to the session's manual host keys or store it
once. The pin fixes which key is accepted. It does not make a weak key
type stronger.

`weakcrypto=refuse` does not stop such a session: it refuses only the
algorithms below the line of the session in use.

**What remains weak:** the session to that device uses the weak
algorithms. For group 1 the manual states: "Neither we nor current SSH
standards recommend using this method any longer". Keep such devices on a
management network.


## 5. KiTTY++ and OpenSSH 10.6

OpenSSH 10.6p2 (client defaults from `ssh -G`) next to KiTTY++. "Planned"
marks work that is not in a release.

| Topic | OpenSSH 10.6p2 | KiTTY++ | State |
|---|---|---|---|
| ML-KEM hybrids | `mlkem768x25519-sha256` first by default, `mlkem768nistp256-sha256` supported | all three RFC 10042 names, `mlkem1024nistp384-sha384` too | matches |
| sntrup761 | both names | both names | matches |
| First key exchange by default | `mlkem768x25519-sha256` | `mlkem768x25519-sha256` (new sessions) | matches |
| SHA-1 key exchange, group 1 | supported, not in the defaults | entries of their own below the line | matches |
| RSA key exchange | not supported | `rsa2048-sha256` and `rsa1024-sha1` below the line | differs |
| `curve448-sha512` | not supported | offered in the ECDH entry | differs |
| Post-quantum warning | three lines, INFO level, off when `KexAlgorithms` is set | the same lines, every verbosity, a checkbox | differs in detail (manual) |
| Strict key exchange | `-v00@openssh.com` names | standard and `-v00@openssh.com` names | done |
| Terrapin warning | none, strict key exchange only | warning and confirmation without strict key exchange | differs |
| Host key types | `ssh-dss` not supported, `ssh-rsa` (SHA-1) not in the defaults | `ssh-rsa` an entry of its own below the line, `ssh-dss` below the line (new sessions) | matches |
| `ssh-mldsa44-ed25519` | host key, user key, certificate, CA | host key, user key, certificate and CA since 0.85.1.24 | matches |
| `ssh-mldsa87-p384` | not supported | host key, user key, certificate and CA since 0.85.1.24 | differs |
| Ed448 certificates | not supported (OpenSSH has no Ed448) | `ssh-ed448-cert` (IETF draft draft-ietf-sshm-cert) and `ssh-ed448-cert-v01@openssh.com` (the AsyncSSH library's name) since 0.85.1.24 | differs |
| Ciphers | ChaCha20, AES-GCM, AES-CTR only | AES-CBC an entry of its own below the line, 3DES below the line (new sessions) | matches |
| MACs | UMAC and `-etm` first, no MD5, no `-96` | a list with a "warn below here" entry, `-etm` first, MD5 and `-96` below the line, no UMAC | differs (UMAC) |
| Certificates without names | valid for no host (since 10.3) | the same | matches |
| `hostkeys-00@openssh.com` | `UpdateHostKeys` | host key update | matches |
| `session-bind@openssh.com`, destination rules | ssh-agent | kageant | matches |
| Agent forwarding names | RFC 9987 `agent-req` / `agent-connect` when the server announces `agent-forward` | the same | matches |
| FIDO keys | `sk-` user keys and host keys, resident keys | user keys and their certificates through kageant or the key file, no `sk-` host keys, no resident keys on Windows | differs |

A changed default order reaches new sessions only: ML-KEM first, DSA
and 3DES below the line. An entry split off in 0.85.1.24 (the SHA-1 key
exchanges, `ssh-rsa`, AES-CBC) takes its place below the line in saved
sessions too: an old device that connected without a question with
0.85.1.23 can get the weak-crypto prompt now. Section 4 applies.


## 6. The SSH servers KiTTY++ is tested against

Since 0.85.1.24 the test gate of a release holds an automated
interoperability test against the servers below. The servers are built from their published source
(signatures and checksums checked) and run on a local Linux system. kitty.exe
runs in a Windows 11 virtual machine at 200% display scaling, klink next to
it. The released 0.85.1.23 and older were not tested this way.

| Server | Tested | What the test checks |
|---|---|---|
| OpenSSH 10.6p2 | since 0.85.1.24 | every key exchange OpenSSH offers, one at a time (each connects, or is refused below the "warn below here" entry). strict key exchange. more than 1000 rekeys during a 20 MB transfer with each of five ciphers. the post-quantum warning in kitty.exe and klink. a rekey that falls back to a classical key exchange. Apply of a changed Kex list in Change Settings. the MAC list: the `-etm` form first, `hmac-md5` alone stops klink `-batch`. agent forwarding under the RFC 9987 name `agent-req`, the forwarded agent reachable on the server. an `ssh-mldsa44-ed25519` user key logs in (also through kageant). a server with only an `ssh-mldsa44-ed25519` host key: klink connects, the fingerprint is `ssh-keygen -l`'s, the key is stored and found in the store again. a server with both an Ed25519 and an ML-DSA host key: a stored Ed25519 key stays in use. `ssh-mldsa44-ed25519-cert`: a host certificate accepted through a trusted CA under `-batch` (refused without the CA), a user certificate logs in with the CA as the only line in `authorized_keys`. certificates from `ssh-keygen -s` checked by KiTTY++, certificates from KiTTY++ read by `ssh-keygen -L` (a changed byte refused), CAs of another key type both ways. RFC 4716 public key files: `ssh-keygen -i` reads kittygen-cli's file, kittygen-cli reads `ssh-keygen -e`'s file |
| OpenSSH 10.6p2, standard strict key exchange names only | since 0.85.1.24 | strict key exchange under `kex-strict-s` (draft-ietf-sshm-strict-kex) |
| OpenSSH 10.6p2 without strict key exchange | since 0.85.1.24 | the Terrapin warning: klink with `-batch` stops, kitty.exe shows the confirmation. `weakcrypto=refuse`: klink and kitty.exe end the connection with the "Refused" line, no confirmation |
| OpenSSH 10.5p1 (the ML-DSA names of 10.4 and 10.5) | since 0.85.1.24 | `ssh-mldsa44-ed25519-cert-v01@openssh.com`: a host certificate from an ML-DSA-44 CA accepted through a trusted CA under `-batch` (refused without the CA). an Ed25519 host certificate and an Ed25519 user certificate from a CA key `ssh-mldsa44-ed25519@openssh.com`. certificates from `ssh-keygen -s` checked by KiTTY++, certificates from KiTTY++ read by `ssh-keygen -L` (a changed byte refused), CAs of another key type both ways. 10.5p1 enables ML-DSA in none of its default lists: the test server enables it |
| OpenSSH development version (openssh-portable master after 10.6p2, at a fixed commit, no release signature) | since 0.85.1.24 | `ssh-mldsa87-p384`: user keys from OpenSSH and from kittygen-cli log in by file and through kageant, a server with only an `ssh-mldsa87-p384` host key (the fingerprint is `ssh-keygen -l`'s), signatures both ways (`ssh-keygen -Y`). `ssh-mldsa87-p384-cert` host and user certificates as for 10.6p2 above. RFC 4716 files of both ML-DSA types both ways, a certificate of about 9 KB in an RFC 4716 file read by `ssh-keygen -i` |
| OpenSSH 7.4p1 (CentOS 7 era) | since 0.85.1.24 | login with the defaults. a server limited to `diffie-hellman-group1-sha1` gets the weak-crypto confirmation. agent forwarding under the older name `auth-agent-req@openssh.com` |
| OpenSSH 6.6p1 (Ubuntu 14.04 era) | since 0.85.1.24 | the same as 7.4p1 |
| OpenSSH 5.3p1 (CentOS 6 era) | since 0.85.1.24 | `ssh-rsa` host key: the weak-crypto confirmation and the line naming "RSA (SHA-1, ssh-rsa)". a session with that entry above the line connects without a question. a server limited to `blowfish-cbc`. `weakcrypto=refuse`: klink and kitty.exe end the connection with the "Refused" line, no confirmation |
| Dropbear 2016.74 | since 0.85.1.24 | login with the defaults. a session whose cipher list starts with the "warn below here" entry |
| AsyncSSH 2.24.1 (Python) | since 0.85.1.24 | the key exchange `mlkem1024nistp384-sha384`, chosen also when the server lists ML-KEM-768 first. an Ed448 host key (the fingerprint checked) and an Ed448 user key. `curve448-sha512`. every key exchange, cipher, MAC and host key algorithm AsyncSSH offers, one at a time: each connects, is refused below the "warn below here" entry, or gets "Couldn't agree" when KiTTY++ does not have it. all at once: the server reports KiTTY++'s first choice of each kind. Ed448 certificates (`ssh-ed448-cert-v01@openssh.com`, AsyncSSH's name): a host certificate accepted through a trusted CA, a user certificate logs in. certificates from AsyncSSH checked by KiTTY++, certificates from KiTTY++ read by AsyncSSH (a changed byte refused) |

The old servers use OpenSSL 1.0.2u, the last release of that line. For each
server the test records which algorithms were negotiated. A server that
could not be built or started counts as not tested, never as passed.

Ed448 certificates are tested against AsyncSSH only, on purpose. OpenSSH
has no Ed448: OpenSSH 10.6p2 and its development version refuse an Ed448
certificate file. The name `ssh-ed448-cert-v01@openssh.com` ends in
`@openssh.com`, but it is AsyncSSH's name, formed after OpenSSH's names
for the other types. KiTTY++ follows AsyncSSH for Ed448 certificates. The
tests do not claim OpenSSH compatibility for them.

Planned, together with the ML-DSA signatures (section 5):

| Server or library | For |
|---|---|
| Rebex Buru SFTP Server 2.23 (Rebex library 8.0) | `ssh-mldsa44-ed25519` and `ssh-mldsa87-p384` host keys and user keys: a second server with `ssh-mldsa87-p384`, from another vendor |
| cbssh (ConnectBot's SSH library) | a second, independent check of both ML-DSA signatures as a client |
| Windows CNG (Windows 11) | the ML-DSA part of both signatures, checked with the operating system's own implementation |

The ML-DSA names of OpenSSH 10.4 and 10.5
(`ssh-mldsa44-ed25519@openssh.com`, its certificate
`ssh-mldsa44-ed25519-cert-v01@openssh.com`) have the same wire format as
the 10.6 names. Only the names differ. The signature code (`ssh-mldsa-eddsa.c`, the ML-DSA library
`libcrux-mlkem-mldsa.c`) of 10.4p1, 10.5p1 and 10.6p2 was compared on
2026-12-06: the same message, labels and key layout. That is why the
OpenSSH 10.4/10.5 entry sits above the line.


## 7. Further reading

SSH protocol (IETF):

- [RFC 4251: The Secure Shell (SSH) Protocol Architecture](https://www.rfc-editor.org/rfc/rfc4251)
- [RFC 4252: The Secure Shell (SSH) Authentication Protocol](https://www.rfc-editor.org/rfc/rfc4252)
- [RFC 4253: The Secure Shell (SSH) Transport Layer Protocol](https://www.rfc-editor.org/rfc/rfc4253)
- [RFC 4254: The Secure Shell (SSH) Connection Protocol](https://www.rfc-editor.org/rfc/rfc4254)
- [RFC 4344: The Secure Shell (SSH) Transport Layer Encryption Modes](https://www.rfc-editor.org/rfc/rfc4344)
- [RFC 5647: AES Galois Counter Mode for the Secure Shell Transport Layer Protocol](https://www.rfc-editor.org/rfc/rfc5647)
- [RFC 5656: Elliptic Curve Algorithm Integration in the Secure Shell Transport Layer](https://www.rfc-editor.org/rfc/rfc5656)
- [RFC 6151: Updated Security Considerations for the MD5 Message-Digest and the HMAC-MD5 Algorithms](https://www.rfc-editor.org/rfc/rfc6151)
- [RFC 6668: SHA-2 Data Integrity Verification for the Secure Shell (SSH) Transport Layer Protocol](https://www.rfc-editor.org/rfc/rfc6668)
- [RFC 8308: Extension Negotiation in the Secure Shell (SSH) Protocol](https://www.rfc-editor.org/rfc/rfc8308)
- [RFC 8332: Use of RSA Keys with SHA-256 and SHA-512 in the Secure Shell (SSH) Protocol](https://www.rfc-editor.org/rfc/rfc8332)
- [RFC 8709: Ed25519 and Ed448 Public Key Algorithms for the Secure Shell (SSH) Protocol](https://www.rfc-editor.org/rfc/rfc8709)
- [RFC 8731: Secure Shell (SSH) Key Exchange Method Using Curve25519 and Curve448](https://www.rfc-editor.org/rfc/rfc8731)
- [RFC 8758: Deprecating RC4 in Secure Shell (SSH)](https://www.rfc-editor.org/rfc/rfc8758)
- [RFC 9142: Key Exchange (KEX) Method Updates and Recommendations for Secure Shell (SSH)](https://www.rfc-editor.org/rfc/rfc9142)
- [RFC 9941: Secure Shell (SSH) Key Exchange Method Using Hybrid Streamlined NTRU Prime sntrup761 and X25519 with SHA-512](https://www.rfc-editor.org/rfc/rfc9941)
- [RFC 9987: Secure Shell (SSH) Agent Protocol](https://www.rfc-editor.org/rfc/rfc9987)
- [RFC 10042: Post-Quantum/Traditional Hybrid Key Exchange with the Module-Lattice-Based Key-Encapsulation Mechanism for Use in SSH](https://www.rfc-editor.org/rfc/rfc10042)

Drafts of the IETF Secure Shell Maintenance (sshm) working group
([datatracker.ietf.org/wg/sshm](https://datatracker.ietf.org/wg/sshm/about/)).
A draft changes until it is an RFC: read the current revision.

- [draft-ietf-sshm-strict-kex: SSH Strict KEX extension](https://datatracker.ietf.org/doc/draft-ietf-sshm-strict-kex/)
- [draft-ietf-sshm-composite-sigs: Post-Quantum Composite Signatures in SSH](https://datatracker.ietf.org/doc/draft-ietf-sshm-composite-sigs/)
- [draft-ietf-sshm-cert: SSH Certificate Format](https://datatracker.ietf.org/doc/draft-ietf-sshm-cert/)

OpenSSH:

- [OpenSSH: Specifications](https://www.openssh.org/specs.html): every
  protocol document OpenSSH implements, its own extensions included.
- [OpenSSH: Post-Quantum Cryptography](https://www.openssh.org/pq.html):
  the reason for the post-quantum warning.
- [OpenSSH release notes](https://www.openssh.org/releasenotes.html)

Post-quantum cryptography (NIST):

- [FIPS 203: Module-Lattice-Based Key-Encapsulation Mechanism Standard](https://csrc.nist.gov/pubs/fips/203/final) (ML-KEM)
- [FIPS 204: Module-Lattice-Based Digital Signature Standard](https://csrc.nist.gov/pubs/fips/204/final) (ML-DSA)
- [FIPS 205: Stateless Hash-Based Digital Signature Standard](https://csrc.nist.gov/pubs/fips/205/final) (SLH-DSA)
- [NIST IR 8547: Transition to Post-Quantum Cryptography Standards](https://csrc.nist.gov/pubs/ir/8547/final)
- [NIST SP 800-57 Part 1 Rev. 5: Recommendation for Key Management](https://nvlpubs.nist.gov/nistpubs/SpecialPublications/NIST.SP.800-57pt1r5.pdf) (security strengths, tables 2 and 4)
- [RFC 9964: ML-DSA for JOSE and COSE](https://www.rfc-editor.org/rfc/rfc9964)
- [Rivest, Silverman: Are 'Strong' Primes Needed for RSA?](https://eprint.iacr.org/2001/007)

Algorithms below "warn below here" (NIST, attacks):

- [FIPS 186-5: Digital Signature Standard (DSS)](https://nvlpubs.nist.gov/nistpubs/FIPS/NIST.FIPS.186-5.pdf) (DSA no longer approved for signing)
- [NIST SP 800-131A Rev. 2: Transitioning the Use of Cryptographic Algorithms and Key Lengths](https://nvlpubs.nist.gov/nistpubs/SpecialPublications/NIST.SP.800-131Ar2.pdf) (Triple DES)
- [SHA-1 is a Shambles](https://eprint.iacr.org/2020/014) (Leurent, Peyrin 2020: chosen-prefix collisions)
- [Sweet32: Birthday attacks on 64-bit block ciphers](https://sweet32.info/) (3DES, Blowfish)
- [Terrapin attack](https://terrapin-attack.com/) (CVE-2023-48795)
- [OpenSSH security advisory: CBC plaintext recovery](https://www.openssh.org/txt/cbc.adv) (CVE-2008-5161)

National recommendations:

- [BSI TR-02102-4: Cryptographic Mechanisms: Recommendations and Key Lengths - Use of Secure Shell (SSH)](https://www.bsi.bund.de/SharedDocs/Downloads/EN/BSI/Publications/TechGuidelines/TG02102/BSI-TR-02102-4.html)
  (Federal Office for Information Security, Germany, version 2026-01)
- [BSI TR-02102-1: Cryptographic Mechanisms: Recommendations and Key Lengths](https://www.bsi.bund.de/SharedDocs/Downloads/EN/BSI/Publications/TechGuidelines/TG02102/BSI-TR-02102-1.html)
  (version 2026-01: key lengths, hybrid post-quantum signatures)
- [NSA: Immediate Actions to Push Toward Post-Quantum](https://media.defense.gov/2026/Dec/01/2004039413/-1/-1/0/CSA_Immediate_Actions_Push_Toward_PQC.PDF)
  (cybersecurity advisory, December 2026: CNSA 2.0 and CNSA 1.0 algorithms)

In the KiTTY++ manual: the Kex, Host Keys, Cipher, Auth and GSSAPI panels
of the configuration chapter, plus the kageant chapter. In this folder:
[SSH-CERTIFICATES.md](SSH-CERTIFICATES.md), [FIDO-KEYS.md](FIDO-KEYS.md),
[AGENT-FORWARDING.md](AGENT-FORWARDING.md), [GROUP-POLICY.md](GROUP-POLICY.md).
