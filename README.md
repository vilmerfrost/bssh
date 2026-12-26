<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bssh" height="56">
</picture>

`bssh` is a speed-of-light remote execution, content-addressed delta sync, persistent PTY terminal, mobile PWA bridge, and MCP server written in [Blood](https://blood-lang.org). It reuses standard OpenSSH Ed25519 keys, encrypts every frame with ephemeral X25519 + ChaCha20-Poly1305, runs in **~3.6 MB** idle RAM, and falls back cleanly to stock `ssh` behind `BSSH_OFF=1`.

> **Security note:** `bssh` binds to `127.0.0.1` (or your explicit Tailscale/WireGuard IP) by default and refuses `0.0.0.0`/`[::]` without `--allow-public`. It does not verify `known_hosts`, so run it on localhost or a private VPN you trust, and keep `ssh` installed.

## Round trips

How many times a message has to reach the other machine and come back before a small command is done. Fewer is better.

<!-- picture -->
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/round-trips-dark.svg">
  <img src="docs/round-trips-light.svg" alt="Round trips to run one command. Open connection: bssh 1, ssh 2. New connection: bssh 4, ssh 9." width="760">
</picture>
<!-- end picture -->

When a round trip takes 100 ms, a command over a new connection takes about 0.4 seconds with `bssh` and 0.9 with `ssh`. Over an open one it takes about 0.1 and 0.2.

These come from medians of 11 runs of `true` with `bssh` 0.1.0 and OpenSSH 10.5 on one Mac, through a local proxy that added 50, 100 and 200 ms per round trip. New connections include one round trip for TCP, which the proxy hides. `ssh` also does more while it connects, such as checking the server. [Full benchmarks & status](STATUS.md)

## Build

```sh
blood build --release -o bssh    # needs Blood 0.0.23; builds a single 2.3 MB binary
```

## Quick Start (Zero-Flag Daily Driver)

```sh
./bssh up                        # auto-creates ~/.config/bssh keys & 0600 web token, starts daemon + mobile PWA bridge
./bssh status                    # live PID, RSS, ping RTT, active PTY sessions & mobile URL
./bssh shell                     # opens or re-attaches persistent `main` PTY session (zero flags!)
./bssh ls                        # list live persistent PTY sessions
./bssh qr                        # crisp UTF-8 QR code — scan with iPhone camera for instant one-tap terminal login!
./bssh doctor                    # <50 ms health check (keys, 0600 perms, daemon, mux, Tailscale, ssh fallback)
./bssh fleet                     # ping all hosts from hosts.toml + ~/.ssh/config in parallel
./bssh down                      # cleanly stops the local daemon
```

Every everyday command defaults to `$BSSH_CONFIG_DIR` (`~/.config/bssh`), its `id_ed25519` key (or `~/.ssh/id_ed25519`), and the running local daemon (`127.0.0.1:7722`). Typos get smart Damerau-Levenshtein suggestions across subcommands, host aliases, and live PTY session names (`bssh shlel` -> `Did you mean: bssh shell?`).

## Mobile WebTerminal PWA & QR Instant Pairing

`bssh up` starts an offline-capable, zero-CDN mobile WebTerminal bridge sharing the exact same live `PtyManager` as desktop `bssh shell`/`attach` (dual CLI + mobile live streaming in `<1 ms` on loopback).

- Run `bssh qr` and point an iPhone camera at your terminal: it encodes a one-time pairing token (`/?pair=...`) that exchanges via `POST /api/auth` for an `HttpOnly; SameSite=Strict` cookie and immediately scrubs `?pair=` from the URL bar with `history.replaceState`.
- Built-in safe-area mobile QOL toolbar above the iOS keyboard: sticky `Ctrl`, `Esc`, `Tab`, arrow keys, `/`, `|`, `~`, `-`, `^C`, `^D`, `^R`, `^L`, `Copy`, `Paste` sheet, editable `Snippets` chips, `Sessions` drawer, floating `↓ Live` snap-to-bottom button, live `ms` RTT badge, and `A-`/`A+` font-size controls.
- Strict same-origin (`Origin`) CSWSH validation (`403`) and constant-time token verification (`401`).

## Remote Exec, Single-Flight Run, Delta Sync & Drop-in Shorthand

```sh
./bssh exec -- uname -a                                            # run on local daemon (zero flags)
./bssh run --sync ./app:/srv/app --filter -- blood test            # 1-flight delta sync + exec + remote lossless-error filter
./bssh sync ./project 127.0.0.1:7722:/srv/project                  # zstd content-addressed delta sync (respects .gitignore & secret fence)
./bssh prod -- uname -a                                            # drop-in ssh shorthand via hosts.toml or ~/.ssh/config with auto mux reuse
./bssh exec prod --fallback-ssh -- uname -a                        # explicit ControlMaster ssh fallback
```

Set `BSSH_OFF=1` at any time to bypass the daemon cleanly (exit code `78` in CLI, `{ "bypassed": true }` in MCP).

## Shell Completions, Background Service & Agent MCP

```sh
eval "$(./bssh completion zsh)"                                    # also supports `bash` and `fish` (subcommands, hosts & live sessions)
./bssh service install --dry-run                                   # preview macOS launchd plist or Linux systemd --user unit
./bssh mcp                                                         # stdio JSON-RPC 2.0 MCP server (zero-key-arg defaults)
```

MCP exposes `bssh_exec`, `bssh_sync`, `bssh_run`, `bssh_sessions`, `bssh_hosts`, `bssh_doctor`, and `bssh_fleet` — `addr` and `key` are optional when targeting `"local"` or a configured host alias, with secret redaction and `BSSH_OFF=1` fail-open.

## Verification

```sh
blood check && blood lint && blood test
./bssh torture-check --all                                         # 16/16 isolated loopback security, PTY, QR & streaming torture checks
```

[Design](DESIGN.md) · [Plan](PLAN.md) · [Status](STATUS.md)

## License

[MIT](LICENSE).
