<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bssh" height="56">
</picture>

`bssh` is a speed-of-light remote execution, cross-machine offload, content-addressed delta sync, verified file copy, persistent PTY terminal, federated multi-host mobile PWA hub, agent job broker, encrypted port forwarder, and MCP server written in [Blood](https://blood-lang.org). It reuses standard OpenSSH Ed25519 keys, encrypts every frame with ephemeral X25519 + ChaCha20-Poly1305, runs in **~4.3 MB** idle RAM, and falls back cleanly to stock `ssh` behind `BSSH_OFF=1`.

> **Security note:** `bssh` binds to `127.0.0.1` (or your explicit Tailscale/WireGuard IP) by default and refuses `0.0.0.0`/`[::]` without `--allow-public`. Each daemon proves its own Ed25519 host key, and clients pin that key on first use and refuse a changed one. Daemons older than 1.1 have no host key and stay unverified until you [upgrade](#upgrade-the-fleet) them. Run `bssh` on localhost or a private VPN, and keep `ssh` installed.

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
blood build --release -o bssh    # built with Blood 0.0.25; one 3.2 MB binary
```

## Quick Start (Zero-Flag Daily Driver)

```sh
./bssh up                        # auto-creates ~/.config/bssh keys & 0600 web token, starts daemon + mobile PWA hub
./bssh status                    # live PID, RSS, ping RTT, active PTY sessions & mobile URL
./bssh shell                     # opens or re-attaches persistent `main` PTY session; survives dropped connections
./bssh ls                        # list live persistent PTY sessions
./bssh qr                        # crisp UTF-8 QR code — scan with iPhone camera for instant one-tap terminal login!
./bssh doctor                    # <50 ms health check (keys, 0600 perms, daemon, mux, Tailscale, ssh fallback)
./bssh fleet                     # ping all hosts from fleet.toml + hosts.toml + ~/.ssh/config in parallel
./bssh down                      # cleanly stops the local daemon
```

Every everyday command defaults to `$BSSH_CONFIG_DIR` (`~/.config/bssh`), its `id_ed25519` key (or `~/.ssh/id_ed25519`), and the running local daemon (`127.0.0.1:7722`). Typos get smart Damerau-Levenshtein suggestions across subcommands, host aliases, and live PTY session names (`bssh shlel` -> `Did you mean: bssh shell?`).

## Offload Work to Another Machine

```sh
./bssh offload vps-1 -- make test                                  # sync this directory, run there, stream the filtered output
./bssh offload --group linux --auto-pick --arch x86_64 \
  --cmd 'make release' --pull dist/app.tar.gz --timeout 20m        # least busy matching host; artifact pulled and SHA-256 checked
```

- **Workspace:** each project directory gets its own persistent workspace on the target (`~/.bssh/offload/`), one per `--lane NAME`. Files the remote build creates stay there, so the next run starts warm. Files you delete locally are deleted there too. Run one offload per lane at a time.
- **What is sent:** everything except `.git`, `.venv`, `venv`, `node_modules`, `target`, Python caches, `*.o`, `*.so`, `*.dylib`, `*.dll`, `*.exe` and what your `.gitignore` files list. These names match at any depth; re-include a path with a `.gitignore` line such as `!src/target/`. Secrets (`.env*`, `*.pem`, `*.key`, SSH keys) are never sent, and symlinks are skipped.
- **Command:** `-- CMD ARGS` keeps the arguments exact; `--cmd 'SCRIPT'` runs a shell script. The exit code is the command's own. `--timeout` covers the whole call, kills the remote process group and exits `124`.
- **Artifacts:** `--pull REMOTE_REL[:LOCAL]` can be repeated. Artifacts are also pulled when the command fails, but not after a timeout.
- **Output:** the daemon-side log filter is on; `--raw` turns it off. `--json` prints one report with host, timings, exit code, artifacts and output.

## Copy Files

```sh
./bssh cp ./app.tar.gz vps-1:/srv/                                 # upload; also HOST:PATH -> local
./bssh pull vps-1:/var/log/app.log                                 # download into the current directory
```

Copies stream in 1 MiB chunks and send only the chunks that changed. The whole file must match its SHA-256 before it replaces the old one in one atomic step. The executable bit is kept. Secret file names and private key contents are refused in both directions. Copying whole directories is the job of `bssh sync`.

## Upgrade the Fleet

```sh
./bssh upgrade vps-1 --bin ./bssh-linux --dry-run                  # show OS, version, path and SHA-256; change nothing
./bssh upgrade @linux --bin ./bssh-linux                           # all hosts of the group in parallel
```

The new binary is checked for the right OS and CPU, uploaded beside the old one, verified by SHA-256 and started once with `--version` before it takes the old one's place. The old binary stays as `<bin>.prev`. The daemon then restarts itself with the same process ID, so `launchd` and `systemd` do not notice.

- If shells or jobs are running, the new binary is installed but the restart waits. `--restart-busy` restarts anyway and ends them.
- `--force` accepts a binary whose header names another platform. It must still run on the host.
- Hosts on bssh 0.1 can be upgraded the same way. Their restart takes a few seconds and leaves a small `<bin>.stage` directory behind.

## Host Keys, Dropped Connections & SSH Tunnels

```sh
./bssh known-hosts list                                            # pinned keys and this machine's own fingerprint
./bssh known-hosts remove vps-1                                    # forget a key after you reinstalled a host
./bssh exec vps-1 --strict-host-key -- uptime                      # refuse hosts that are not pinned yet
./bssh exec vps-1 --accept-new-host-key -- uptime                  # replace the pin once
./bssh shell 127.0.0.1:7722 --via-ssh me@vps.example               # reach a daemon behind ssh
```

- **Host keys:** pins live in `$BSSH_CONFIG_DIR/known_hosts` (`0600`). The check happens inside the existing handshake and costs no extra round trip. A changed or missing key stops the command before the client authenticates. `BSSH_STRICT_HOST_KEY=1` makes strict mode the default. The pin belongs to the address you dial.
- **Dropped connections:** `bssh shell` and `bssh attach` check the connection every second, reconnect by themselves and continue at the exact next output byte. What you type while offline is sent afterwards. If more than 256 KB went by in the meantime, `bssh` says how much was skipped. Scripts without a terminal do not reconnect unless you pass `--auto-reconnect`; `--no-auto-reconnect` turns it off.
- **SSH tunnels:** `tunnel_ssh = "me@vps.example"` in `fleet.toml` or `hosts.toml` sends every connection to that host through `ssh`. It uses your normal ssh setup without prompts, so key login must already work. `addr` is then the daemon address as seen from the ssh host and defaults to `127.0.0.1:7722`. A tunnel closes by itself about five minutes after it was opened, once no connection uses it.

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

MCP exposes `bssh_offload` (same options and report as `bssh offload --json`), `bssh_exec`, `bssh_sync`, `bssh_run` (with `group`, `auto_pick`, `need_ram_mb`, `workspace_lane`, `async`), `bssh_pick_host`, `bssh_jobs`, `bssh_cancel`, `bssh_group_run`, `bssh_clip`, `bssh_sessions`, `bssh_hosts`, `bssh_doctor`, and `bssh_fleet` — with secret redaction and `BSSH_OFF=1` fail-open.

## Verification

```sh
blood check && blood lint && blood test
./bssh torture-check --all                                         # 27/27 isolated multi-daemon loopback torture checks
```

[Design](DESIGN.md) · [Plan](PLAN.md) · [Status](STATUS.md)

## License

[MIT](LICENSE).
