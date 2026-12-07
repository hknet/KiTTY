# KiTTY++ Window Title Placeholders

KiTTY++ expands placeholders in the **Window Title** setting. The title then
shows details of the active connection. To use a placeholder, type the
sequence below in the **Window Title** field of a saved session.

## Supported placeholders

| Placeholder | Value shown in the window title |
|-------------|---------------------------------|
| `%%h` | Hostname (the configured host if no hostname is available) |
| `%%s` | Saved session name, folder path included (`Linux\web\srv01`) |
| `%%u` | Username configured for the session |
| `%%p` | Port number |
| `%%P` | Protocol display name (e.g. `SSH`) |
| `%%f` | Folder path of the saved session (`Linux\web`). For a session filed by its Folder value only: that value. For a session in no folder: `Default` |
| `%%l` | List of local forwarded ports (blank if none are configured) |
| `%%d` | List of dynamic/SOCKS forwarded ports (blank if none are configured) |

Any other `%%X` sequence is shown as a literal `%X`.

## Examples

The window title

```text
%%h - %%s
```

produces a title such as:

```text
oakleaf.example.net - my-session
```

An example with all placeholders:

```text
host=%%h | sess=%%s | user=%%u | port=%%p | proto=%%P | folder=%%f | local=%%l | dynamic=%%d
```

## Notes

- Placeholders are expanded when the window title is set up and on
  reconfiguration. If the title contains placeholders, KiTTY++ expands it
  again even when only dependent settings changed (host, username, port,
  protocol, folder or port forwardings).
- Remote programs can change the window title after login with terminal
  title escape sequences. A placeholder title may then appear briefly and
  change to something like `user@host:~`. To keep the expanded title, enable
  **Terminal → Features → Disable remote-controlled window title changing**
  for the session. In saved settings this is `NoRemoteWinTitle=1`.
- `%%s` is filled in when a saved session is loaded. If a host is entered on
  the command line without a saved session, `%%s` is blank.
