<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bssh" height="56">
</picture>

## Version 1.7.0

Local telemetry records exit 77 as `refused` and 124 as `timeout`.

### Sync a directory

`bssh sync ./src build:/srv/src` checks each relative path with `bsafe` before hashing. The same rules protect remote writes and `--delete`. They cover credential directories, `.kube/config`, `.envrc`, Terraform variables, backups, host keys and `web.token`, including uppercase names. A gitignore exception cannot override the fence.

Sync skips local symlinks and every ASCII spelling of `.git`, including `.GIT`. The client checks the complete list of requested files against its scan before opening any file. The daemon refuses symlinks anywhere below the destination root on a requested path. Update both ends for this protection. Changed files over 3 MiB require a daemon that advertises safe streamed sync. Older daemons get an upgrade error for these files.

Sync and `run --sync` reuse local BLAKE2s digests when the relative path, device, inode, size, mtime and ctime match. The two times use nanoseconds. Each source root has an atomic `0600` index under `~/.bssh-sync-cache/` (`0700`). It contains only hashed keys and digests. Sync skips the cache directory and disables caching if the directory overlaps the source. A missing or damaged index triggers fresh hashing. The daemon still checks its own files.

### Use a temporary Boat sandbox

```sh
bssh boat SANDBOX_ID                   # check readiness with uname -sm
bssh boat SANDBOX_ID -- make test      # execute in the existing sandbox
```

Use a signed-in Boat CLI and an explicit ID. The command passes output and exit status through from `boat --no-update exec`. It leaves fleet files, host pins and lease lifetime alone. It refuses SSH connection flags and the aliases `current` and `self`. An active bssh policy blocks Boat with exit 77 because it cannot verify an SSH host key. `BSSH_OFF=1` exits 78.

### Hub and terminal

Remote session creation uses the same 2.5-second authenticated dial budget as fleet probes. Once a remote terminal attaches, writes get 10 seconds and reads can remain idle.

The hub rejects malformed authorization headers and caps timeouts at 365 days. HTTP requests have 10 seconds for headers and body. Fleet probes allow 2.5 seconds to connect and use the remaining time for socket I/O. The web app shares one outstanding fleet refresh.

Terminal reattachment replays output before reporting the exit code, including on a remote hub. Each PTY subscriber can queue 64 chunks. Reconnect a slow client to replay the last 256 KiB. Scrolling a full 4,000-line terminal removes only the evicted rows. The daemon wakes the PTY pump by pipe and reads process memory without starting another program.

Plain exec delivers stderr while stdout is quiet. Filtered runs send the stable prefix of the first two stderr lines early and filter the rest at completion. With `--json`, a configuration or transport failure before any output returns one object with `ok`, `error` and `exit_code`. I/O errors include the OS reason.

`bssh shell` behaves like a local terminal. Ctrl-C, Tab and Backspace act in the remote shell, the remote window follows yours, you get your own login shell, and a host that restarts gives you a fresh session. The login shell needs a remote daemon from 1.5.1 or later. [Details](#the-terminal)

Run `bssh build -- uname -sm` with a configured host alias in place of `build`. Use `bssh exec --help` for connection options. `bssh status` reuses one authenticated connection for ping and session count. The mobile URL requires a token or passkey. JSON `web_auth` reports `disabled` when there is no listener.

Use `bssh COMMAND --help` for usage. Invalid flags, repeated single-value options and missing inputs exit 2 with an example.

`bssh` is a speed-of-light remote execution, cross-machine offload, content-addressed delta sync, verified file copy, persistent PTY terminal, federated multi-host mobile PWA hub, agent job broker, encrypted port forwarder, and MCP server written in [Blood](https://blood-lang.org). It reuses standard OpenSSH Ed25519 keys, encrypts every frame with ephemeral X25519 + ChaCha20-Poly1305, runs in **~4.7 MB** idle RAM, and exits 78 on remote commands when `BSSH_OFF=1`.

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
blood build --release -o bssh    # Blood 0.0.28 with bsafe and btelemetry 0.4.0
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

### The terminal

- **Keys:** every key goes to the remote shell. Only Ctrl-] stays local: it detaches and leaves the session running. Your terminal settings return however `bssh` ends, also after `kill`.
- **Window size:** the session starts with the size of your window and follows it while you resize. `--rows` and `--cols` set a fixed size. Without a terminal the size is 24x80.
- **Login shell:** without `--shell` you get your own shell, started as a login shell in your home directory: `$SHELL` of the daemon, else the shell of your account, else `zsh` on macOS and `bash` on Linux, else `/bin/sh`. Missing `HOME`, `USER`, `LOGNAME` and `SHELL` are filled in from your account. The web app and MCP use the same rule.
- **Host not up yet:** on a terminal, `bssh shell` waits for a host that does not answer and connects when it is back. After 2 seconds it says so once. A refused key, a changed host key or a wrong setting still ends it at once, and so does `--no-auto-reconnect` (or `--no-reconnect`).
- **Host restarted:** the old shell is gone, so `bssh shell` opens a fresh session with the same name and says so. What you typed in the meantime is dropped, because it was meant for the old shell. `bssh attach` never creates a session: it ends with a message.
- **Give up while offline:** Ctrl-C (exit code 130) or Ctrl-] (exit code 0).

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
- **Bring changes back:** `--back dist,report.xml` copies files or whole directories to the same relative path in `--dir`. Repeat it or use commas. Absolute paths, `..`, `.git`, secret names and symlinks on either side are refused before anything is written, so nothing lands outside `--dir`.
- **Warm dependencies:** with a `package-lock.json`, `pnpm-lock.yaml` or `uv.lock`, the command gets `BSSH_LOCKFILE_SHA256` and `BSSH_DEP_CACHE_DIR`, a directory on the target that stays the same until a lockfile or the platform changes. `--json` reports the hash and whether the cache was warm. Your command decides what to put there.
- **Output:** the daemon-side log filter is on; `--raw` turns it off. `--json` prints one report with host, timings, exit code, artifacts and output.

## Pipe Input and Mirror a Directory

```sh
cat script.py | ./bssh exec vps-1 -- python3 -                     # piped or redirected stdin reaches the remote command
./bssh mirror ./app vps-1:/srv/app                                 # send every change within a moment of saving; Ctrl-C stops
./bssh mirror ./app vps-1:/srv/app --once --json                   # one pass, then exit
```

- **Stdin:** `exec` and `run` on one host forward stdin when it is a pipe or a file, and close it at the end. In a `while read` loop, pass `-n` so the command does not eat the loop's input. `@group`, `--sudo`, `--async`, `offload` and daemons before this version get no stdin.
- **Mirror:** sends only changed files, with the same ignore and secret rules as `offload`. While it runs, a file you delete here is deleted there if this run mirrored it. Everything else on the target stays. `--once` never deletes. It reconnects by itself.

## Limit What an Agent May Do

```toml
# agent.toml
allowed_hosts = ["build-*"]
allowed_cwd_prefixes = ["/srv/work"]
allowed_cmd_prefixes = ["make", "cargo test"]
denied_cmd_prefixes = ["git push"]
max_timeout_ms = 600000
allow_back_pull = false
```

```sh
BSSH_POLICY=agent.toml ./bssh exec build-1 --cwd /srv/work --timeout 5m -- make test
```

`--policy FILE` or `BSSH_POLICY` applies to every command that reaches a machine, and to `bssh mcp`. With both set, both must agree. A refusal happens before anything is dialed, names the rule and exits `77`; `--json` prints `{"ok":false,"denied":true,...}`. An unreadable file, an unknown key or a missing `--timeout` or `--cwd` that a rule needs is refused too.

- `allowed_cmd_prefixes` is the strong rule. Every command inside `sh -c '...'` must be listed, and `$(...)` is refused. Listing an interpreter such as `python3` allows everything it can run.
- `denied_cmd_prefixes` looks through paths, `env`, `sudo` and shells, but it is a guard rail and can be tricked.
- With `allowed_cwd_prefixes` or `allowed_cmd_prefixes`, a script in `sh -c '...'` may not redirect to or from a file (`>`, `>>`, `<`, `2>`, `&>`, `>|`), also not inside quotes. `2>&1` is fine under `allowed_cwd_prefixes` alone.
- `--mux-sock` and the MCP argument `mux_sock` are refused under every policy, because a socket does not prove which host answers.
- A host from `--ssh-config` needs its name and its real address on `allowed_hosts`, and a proxy in that file is refused. In your own `~/.ssh/config` the name is enough. `denied_hosts` applies to the real address in both cases.
- Shells, tunnels and mux agents are checked as the commands `bssh shell`, `bssh port` and `bssh mux`.
- The check runs in the client. It stops mistakes and stray agents, not someone who holds your key and can change the environment.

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

- If shells or jobs are running, the new binary is installed but the restart waits. `--restart-busy` restarts anyway and ends them; an attached `bssh shell` then opens a fresh session.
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
- **Dropped connections:** `bssh shell` and `bssh attach` check the connection every second, reconnect by themselves and continue at the exact next output byte. What you type while offline is sent afterwards, unless the [host restarted](#the-terminal). After 3 seconds `bssh` says once that it is reconnecting. If more than 256 KB went by in the meantime, `bssh` says how much was skipped. Scripts without a terminal do not reconnect unless you pass `--auto-reconnect`; `--no-auto-reconnect` turns it off.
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

- **Federated Web Hub (`bssh hub` / `bssh up`):** Proxies WebSocket PTY streams (`/ws/pty/:host/:session`) and REST APIs (`/api/fleet`, `/api/hosts/:host/sessions`, `POST /api/hosts/:host/exec`, `GET/POST /api/clip`, `GET /api/hosts/:host/jobs`, `POST /api/hosts/:host/jobs/:id/cancel`) to any configured fleet machine over pooled encrypted ChaCha20-Poly1305 tunnels.
- **1-Click iPhone 15 Switcher + Live Fleet Pulse Strip:** Tap any machine pill (`[ local ] [ home-pc ] [ vps-1 ]`) with live `CPU% · free RAM · ping ms · active jobs` badges to switch straight into that machine's persistent PTY sessions in ~1 ms on loopback.
- **Silent Auto-Reconnect & 0 External CDNs:** Persists `(host, session)` in `localStorage` and silently reconnects with exponential backoff + scrollback replay on wake or 5G <-> Wi-Fi switches. Still **0 external CDN URLs**!
- **One-Tap QR Pairing (`bssh qr`):** Encodes a one-time pairing token (`/?pair=...`) exchanged via `POST /api/auth` for an `HttpOnly; SameSite=Strict` cookie with immediate `history.replaceState` URL scrubbing, strict same-origin CSWSH protection (`403`), and a full safe-area mobile QOL toolbar (`Ctrl`, `Esc`, `Tab`, arrows, `^C`, `^D`, `^R`, `^L`, `Copy`, `Paste`, `Clip`, `Snippets`, `Sessions`, `↓ Live`, `A-`/`A+`).

### The web app

One page, black and red, no external requests. It works as a normal web page and as a home-screen app.

- **No typing delay:** characters appear at once and are corrected when the machine answers. Password prompts and full-screen programs show only what the machine sends.
- **Drawer (`≡` or `⌘K`):** machines with CPU, memory and ping, open sessions, running jobs with live output and a KILL button, clipboard, snippets, pairing QR and passkeys.
- **Keys on the phone:** one row under the terminal; swipe it for the second page.

### Connect a machine behind NAT

```sh
./bssh hub --host 100.64.0.10                                      # on the hub, on its private address
./bssh agent-connect --relay 100.64.0.10:7722 --name laptop        # on the machine that cannot accept connections
./bssh exec laptop -- uptime                                       # on the hub; also in the web app
```

The machine dials out, opens no port, and reconnects by itself. Its key must be in the hub's `authorized_keys`. **The hub can then run commands on that machine as your user**, so relay only to a hub you trust. The hub keeps a name for the machine that used it first; run `bssh known-hosts remove relay+laptop` there to free it. A hub takes 12 relayed machines with 16 connections each. `--no-relays` turns this off.

### Reach the hub from a phone, with Face ID

```sh
./bssh pair-phone --public-url https://bssh.example.com            # or --host-ip 203.0.113.7 for a free sslip.io name
```

This prints a [Caddy](https://caddyserver.com) block for the HTTPS address and a QR code that works once. It changes nothing on the server. After pairing, tap **Passkey** in the drawer; from then on the phone unlocks with Face ID. Passkeys need HTTPS or `localhost`. The hub stores only public keys, in `passkeys.json` (`0600`). `bssh passkeys list` and `bssh passkeys remove ID` manage them. Removing one does not end a session that is already open; replacing the web token does.

A public address puts the login page on the internet. A private VPN is safer.

## `@groups` Fan-Out, Auto-Pick Job Broker, Per-Lane Workspaces & Safe Sudo

```sh
./bssh exec --timeout 5s vps-1 -- uname -a                         # hard remote + client deadline (500ms, 5s, 2m, 1h, or bare seconds; exit 124 on timeout)
./bssh exec @vps --timeout 30s -- uname -a                         # parallel @group fan-out via PoolTasks
./bssh run @linux --timeout 2m --filter -- blood test              # parallel @group run with daemon-side log filter
./bssh update @linux --dry-run                                     # parallel OS update preview across @group
./bssh pick-host --group linux --os linux --arch x86_64 --need-ram-mb 4096 --json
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

- `bssh_hosts` lists fleet, hosts, relay and configured SSH aliases in CLI order. Use `alias` to select one. The response includes `source`, `addr` and `fallback_ssh`, and omits key paths.
- `bssh_pick_host` accepts `os` and `arch`. Each candidate reports both fields, including rejected candidates.
- `bssh run --async` and `bssh_run` with `async: true` prepare the workspace lane and finish sync before submitting the job. Supply `sync_local` and `sync_remote` together.
- `bssh_jobs` with `action: "logs"` returns up to 16,384 bytes per stream by default. Set `tail_bytes` to change the limit or use `0` for the full stored log.

## Local Usage Log

Each finished call appends one JSON line to `~/.cache/bloodtools/telemetry.jsonl` through [btelemetry](https://github.com/vilmerfrost/btelemetry): the subcommand, the local repository folder name, duration, peak memory, stdout bytes and exit code. It never records arguments, host names, remote commands or output, and nothing leaves the machine. A `bssh HOST -- CMD` call is logged as `host-shorthand`. Long-running commands such as `daemon` and `mcp` add their line when they exit. Set `BLOODTOOLS_TELEMETRY=0` to turn it off, or `BLOODTOOLS_TELEMETRY_FILE=PATH` to move it.

## Verification

```sh
blood check && blood lint && blood test
./bssh torture-check --all                                         # 39/39 isolated multi-daemon loopback torture checks
```

[Design](DESIGN.md) · [Plan](PLAN.md) · [Status](STATUS.md)

## License

[MIT](LICENSE).
