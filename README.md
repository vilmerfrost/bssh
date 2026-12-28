<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bssh" height="56">
</picture>

`bssh` is a speed-of-light remote execution, content-addressed delta sync, persistent PTY terminal, federated multi-host mobile PWA hub, agent job broker, encrypted port forwarder, and MCP server written in [Blood](https://blood-lang.org). It reuses standard OpenSSH Ed25519 keys, encrypts every frame with ephemeral X25519 + ChaCha20-Poly1305, runs in **~3.9 MB** idle RAM, and falls back cleanly to stock `ssh` behind `BSSH_OFF=1`.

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
blood build --release -o bssh    # needs Blood 0.0.23; builds a single 2.9 MB binary
```

## Quick Start (Zero-Flag Daily Driver)

```sh
./bssh up                        # auto-creates ~/.config/bssh keys & 0600 web token, starts daemon + mobile PWA hub
./bssh status                    # live PID, RSS, ping RTT, active PTY sessions & mobile URL
./bssh shell                     # opens or re-attaches persistent `main` PTY session (zero flags!)
./bssh ls                        # list live persistent PTY sessions
./bssh qr                        # crisp UTF-8 QR code — scan with iPhone camera for instant one-tap terminal login!
./bssh doctor                    # <50 ms health check (keys, 0600 perms, daemon, mux, Tailscale, ssh fallback)
./bssh fleet                     # ping all hosts from fleet.toml + hosts.toml + ~/.ssh/config in parallel
./bssh down                      # cleanly stops the local daemon
```

Every everyday command defaults to `$BSSH_CONFIG_DIR` (`~/.config/bssh`), its `id_ed25519` key (or `~/.ssh/id_ed25519`), and the running local daemon (`127.0.0.1:7722`). Typos get smart Damerau-Levenshtein suggestions across subcommands, host aliases, and live PTY session names (`bssh shlel` -> `Did you mean: bssh shell?`).

## Fleet Mesh Hub, 1-Click iPhone 15 Switcher & QR Pairing

Declare your machines and `@groups` in `<config_dir>/fleet.toml`:

```toml
[[hosts]]
name = "home-pc"
addr = "100.64.0.10:7722"
tags = ["linux", "gpu"]
max_jobs = 8

[[hosts]]
name = "vps-1"
addr = "100.64.0.11:7722"
tags = ["linux", "vps"]
max_jobs = 4

[groups]
vps = ["vps-1"]
linux = ["home-pc", "vps-1"]
```

- **Federated Web Hub (`bssh hub` / `bssh up`):** Proxies WebSocket PTY streams (`/ws/pty/:host/:session`) and REST APIs (`/api/fleet`, `/api/hosts/:host/sessions`, `POST /api/hosts/:host/exec`, `GET/POST /api/clip`) to any configured fleet machine over pooled encrypted ChaCha20-Poly1305 tunnels.
- **1-Click iPhone 15 Switcher + Live Fleet Pulse Strip:** Tap any machine pill (`[ local ] [ home-pc ] [ vps-1 ]`) with live `CPU% · free RAM · ping ms · active jobs` badges to switch straight into that machine's persistent PTY sessions in ~1 ms on loopback.
- **Silent Auto-Reconnect & 0 External CDNs:** Persists `(host, session)` in `localStorage` and silently reconnects with exponential backoff + scrollback replay on wake or 5G <-> Wi-Fi switches. Still **0 external CDN URLs**!
- **One-Tap QR Pairing (`bssh qr`):** Encodes a one-time pairing token (`/?pair=...`) exchanged via `POST /api/auth` for an `HttpOnly; SameSite=Strict` cookie with immediate `history.replaceState` URL scrubbing, strict same-origin CSWSH protection (`403`), and a full safe-area mobile QOL toolbar (`Ctrl`, `Esc`, `Tab`, arrows, `^C`, `^D`, `^R`, `^L`, `Copy`, `Paste`, `Clip`, `Snippets`, `Sessions`, `↓ Live`, `A-`/`A+`).

## `@groups` Fan-Out, Auto-Pick Job Broker, Per-Lane Workspaces & Safe Sudo

```sh
./bssh exec --timeout 5s vps-1 -- uname -a                         # hard remote + client deadline (500ms, 5s, 2m, 1h, or bare seconds; exit 124 on timeout)
./bssh exec @vps --timeout 30s -- uname -a                         # parallel @group fan-out via PoolTasks
./bssh run @linux --timeout 2m --filter -- blood test              # parallel @group run with daemon-side log filter
./bssh update @linux --dry-run                                     # parallel OS update preview across @group
./bssh pick-host --group linux --need-ram-mb 4096 --json           # <1 ms live telemetry host placement
./bssh run --group linux --auto-pick --workspace-lane lane-1 \
  --sync ./app:/srv/app --timeout 5m --filter -- blood test        # auto-placed, CoW-isolated per-lane agent run
./bssh jobs                                                        # list active/recent brokered jobs
./bssh job-logs <job_id>                                           # fetch job logs & status
./bssh cancel <job_id>                                             # clean process-group SIGTERM->SIGKILL (0 zombies!)
./bssh sudo --dry-run -- /usr/bin/id                               # daemon-enforced safe sudo (default-deny, root-only, 1-cmd, 0 secret echo)
```

**Hard timeouts (`--timeout <duration>` / `--timeout-ms <ms>`):** Accepts human durations (`500ms`, `5s`, `2m`, `1h`, or bare seconds like `30`; rejects `<= 0` with exit `2`). Enforced on BOTH the remote daemon (kills the entire child process group via `SIGTERM` -> grace -> `SIGKILL` with `0` orphans) AND the client socket (`poll` read/connect deadline so frozen hosts or older daemons can never wedge a caller). Timed-out runs report the timeout clearly, emit `"timed_out": true` in `--json`, and exit `124` (matching GNU `timeout`).

## Encrypted Port Tunnels, Cross-Machine Clipboard & Drop-in Shorthand

```sh
./bssh port home-pc --local 127.0.0.1:8080 --remote 127.0.0.1:3000 # multiplexed encrypted TCP port tunnel
./bssh clip set home-pc --text "hello fleet"                       # encrypted cross-machine clipboard (256 KB cap, blocks private keys)
./bssh clip get home-pc                                            # read remote clipboard
./bssh prod -- uname -a                                            # drop-in ssh shorthand with auto mux reuse
./bssh exec prod --fallback-ssh -- uname -a                        # explicit ControlMaster ssh fallback
```

Set `BSSH_OFF=1` at any time to bypass the daemon cleanly (exit code `78` in CLI, `{ "bypassed": true }` in MCP).

## Shell Completions, Background Service & Agent MCP

```sh
eval "$(./bssh completion zsh)"                                    # also supports `bash` and `fish` (subcommands, hosts & live sessions)
./bssh service install --dry-run                                   # preview macOS launchd plist or Linux systemd --user unit
./bssh mcp                                                         # stdio JSON-RPC 2.0 MCP server (zero-key-arg defaults)
```

MCP exposes `bssh_exec`, `bssh_sync`, `bssh_run` (with `group`, `auto_pick`, `need_ram_mb`, `workspace_lane`, `async`), `bssh_pick_host`, `bssh_jobs`, `bssh_cancel`, `bssh_group_run`, `bssh_clip`, `bssh_sessions`, `bssh_hosts`, `bssh_doctor`, and `bssh_fleet` — with secret redaction and `BSSH_OFF=1` fail-open.

## Verification

```sh
blood check && blood lint && blood test
./bssh torture-check --all                                         # 23/23 isolated multi-daemon loopback torture checks
```

[Design](DESIGN.md) · [Plan](PLAN.md) · [Status](STATUS.md)

## License

[MIT](LICENSE).
