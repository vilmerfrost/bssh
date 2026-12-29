# bssh Status

- **Version:** `1.5.2`
- **Toolchain:** Blood `0.0.26` (pure stdlib + portable POSIX `pty_shim.c` for macOS/Linux `openpty`/`TIOCSWINSZ`/raw terminal mode/native OS telemetry/APFS `clonefile`/process-group teardown, one pinned package, `btelemetry`, for the local usage log, `3.8 MB` release binary)
- **v1.1 Slice 1 is complete:** host-key pinning, byte-exact PTY resume, ssh tunnels, `offload`, `cp`/`pull` and `upgrade`.
- **v1.1 Slice 2 is complete:** stdin forwarding, `--policy` fence, contained `offload --back`, `mirror`, reverse relay, `pair-phone`, passkeys and the new web app. Details are below.
- **Status:** **Slice 4 Complete (Slices 0 -> 4 Shipped)** — Full Fleet Mesh Hub (`fleet.toml` declarative hosts + `@groups`, `76 µs` native OS `SYSINFO` telemetry with 0 shell spawns, parallel `@group` fan-out via `PoolTasks`), Agent Job Broker (`bssh pick-host` / `bssh run --group ... --auto-pick`, `max_jobs` concurrency caps, `bssh jobs`/`job-logs`/`cancel` with guaranteed 0-zombie process-group teardown, APFS CoW `--workspace-lane` isolated remote workspaces, daemon-enforced `--sudo` policy guard with default-deny/root-only/1-command/0-secret-echo), Federated Web Hub (`bssh hub`, pooled encrypted upstream tunnels, `/api/fleet`, `/api/hosts/:host/sessions`, `/api/hosts/:host/exec`, `/ws/pty/:host/:session`, `/api/clip`), 1-Click iPhone 15 Machine Switcher with Live Fleet Pulse Strip + silent `localStorage` auto-reconnect (`0` CDN URLs), multiplexed encrypted TCP port forwarding (`bssh port`), cross-machine clipboard (`bssh clip`), and expanded MCP (`bssh_pick_host`, `bssh_jobs`, `bssh_cancel`, `bssh_group_run`, `bssh_clip`, plus `group`/`auto_pick`/`workspace_lane` on `bssh_run`) all implemented, verified, and benchmarked on `main`.

## Milestones

| Milestone | Status | Notes |
|---|---|---|
| Repo bootstrap & architecture | Done | Standalone Blood package + `DESIGN.md` / `PLAN.md` |
| **Slice 0:** Encrypted Ed25519 daemon + `bssh exec` + `bssh sync` + security torture | **Done** | `blood check` ok, `0` lint findings, `12/12` tests passing, `5/5` torture suite (`7/7` adversarial crypto rejections), `3.22 MB` idle daemon RSS |
| **Slice 1:** `bssh run` (sync+exec+remote-filter) + persistent PTY `attach` + SSH fallback + `bssh mcp` | **Done** | `blood check` ok, `0` lint findings, `17/17` tests passing, `9/9` torture suite, `99.92%` remote-filter wire savings, `6.37 ms` PTY re-attach, `3.39 MB` idle daemon RSS |
| **Slice 2:** Mobile PWA WebTerminal bridge (iPhone -> live persistent PTY sessions) | **Done** | `blood check` ok, `0` lint findings, `20/20` tests passing, `12/12` torture suite, `150 µs` WS reconnect / `686 µs` CLI->WS handoff, `0` external CDN URLs, `3.58 MB` idle daemon RSS |
| **Slice 3:** Flagship daily-driver UX, iPhone 15 live terminal QOL, QR pairing, completions, service installer & zero-arg MCP | **Done** | `blood check` ok, `0` lint findings, `23/23` tests passing, `16/16` torture suite, `239 µs` dual CLI+WS live fan-out, `1 ms` `bssh doctor`, `0` external CDN URLs, `3.64 MB` idle daemon RSS |
| **Slice 4:** Fleet Mesh Hub, 1-click multi-host iPhone switcher + auto-reconnect, `@groups` fan-out, live telemetry + `auto_pick` job broker, per-lane workspaces, safe sudo policy, port tunnels & clipboard | **Done** | `blood check` ok, `0` lint findings, **`25/25` tests passing**, **`22/22` torture suite**, **`76 µs` (`0.08 ms`) warm `SYSINFO` telemetry**, **`1.04 ms` (`1,040 µs`) federated hub WS host switch**, **`0` external CDN URLs**, **`3.91 MB` (`4,000 KB`) idle daemon RSS** |
| **v1.1 Slice 1:** Host-key pinning, PTY byte-offset resume + auto-reconnect, ssh tunnels, `offload`, `cp`/`pull`, `upgrade` | **Done** | `blood check` ok, `0` lint findings, **`40/40` tests passing**, **`27/27` torture suite**, compatible with 0.1 clients and daemons |
| **v1.1 Slice 2:** stdin forwarding, policy fence, `offload --back`, `mirror`, `agent-connect` relay, `pair-phone`, passkeys, web app with local echo and mission control | **Done** | `blood check` ok, `0` lint findings, **`57/57` tests passing**, **`32/32` torture suite**, compatible with v1.1 Slice 1 clients and daemons |
| **1.5.1:** raw local terminal, live window size, login shell, fresh session after a restart, waiting for a host at the start | **Done** | `blood check` ok, `0` lint findings, **`66/66` tests passing**, **`37/37` torture suite**, on macOS arm64 and Linux x86_64 |
| **1.5.2** | Implemented | Bounded daemon I/O, PTY wakeups and queues, WebSocket exit replay, early stderr, native RSS and agent commands |

## 1.5.2 verification

Run the 39 loopback checks with a current release binary. Check 21 reattaches to an exited remote PTY. Check 38 verifies a silent probe, malformed headers, timeout limits, local replay, stalled HTTP clients and stderr timing. Check 39 exercises merged MCP inventory, OS and architecture selection, async lane sync, log limits and CLI errors.

## 1.5.1 Verification (Release Builds on macOS arm64 and Linux x86_64)

New torture checks. Each runs `bssh shell` in a terminal of its own against real daemon processes:

- **33 `local_raw_mode_and_restore`:** `stty` shows `-icanon -echo -isig -ixon -opost` while the shell runs; Backspace and Ctrl-C act in the remote shell; the settings are the same as before after a normal exit, Ctrl-], `SIGTERM`, `SIGHUP` and `SIGINT`.
- **34 `window_size_and_live_resize`:** a 31x97 window gives a 31x97 session; 8 resizes reach the remote terminal in under `1 ms` each; `stty size` follows; `--rows`/`--cols` win; 24x80 without a terminal.
- **35 `login_shell_resolution`:** the account's shell with a login `argv[0]` (`-zsh` on the Mac, `-bash` on Linux) in the home directory; `$SHELL` wins when it can run; a custom program keeps its name; a daemon without `HOME`, `USER`, `LOGNAME` and `SHELL` still gives a full environment.
- **36 `daemon_restart_fresh_session`:** the daemon is killed and started again on its port; the same client process continues in a fresh session with the current window size and one notice, and keys typed for the old shell are dropped; the same holds when the daemon reloads in place, as in `bssh upgrade --restart-busy`; `bssh attach` exits `1` with the reason; Ctrl-C while offline exits `130`.
- **37 `startup_retry_until_host_is_up`:** a client started before the daemon connects by itself after one line about the wait; Ctrl-C also works while a frozen host blocks the connection attempt; `--no-auto-reconnect`, a missing terminal and a refused key fail at once.

Checked by hand: after an outage long enough for a notice, `bash` draws its prompt again below the notice.

Also fixed: a session that was killed and opened again under the same name within a few milliseconds could be taken for the old one and closed (9 of 60 tries, now 0 of 60). `bssh upgrade --restart-busy` told attached clients that their shell was killed, so they ended instead of reconnecting.

## v1.1 Slice 2 Verification (Release Build, Loopback on One Mac)

New torture checks:

- **28 `exec_stdin_forwarding_and_eof`:** `wc -l` counts 3 lines from a pipe; a script on stdin runs; 2.5 MB of random bytes come back identical; an empty stdin and a child that stops reading both end cleanly; daemons without stdin support keep working.
- **29 `policy_fence_and_contained_back`:** denied hosts, directories, commands and timeouts exit `77` and leave no trace, also on an address where nothing listens; an unreadable policy refuses everything; `--back` refuses 6 unsafe names and local, nested and remote symlinks without writing a byte.
- **30 `mirror_and_reverse_relay`:** passes send 3, 0 and 1 files and delete 1, ignored and secret files stay local, remote build output stays; a relayed machine shows up in `/api/fleet`, runs commands and returns 1.5 MB unchanged; another machine cannot take its name; it leaves the list when the link ends.
- **31 `web_app_mission_control_and_passkeys`:** no external URL in the page; live output and KILL work and answer `401`, `403` and `404` where they must; a software passkey enrols and unlocks; 6 forged or replayed sign-ins are refused.
- **32 `policy_bypass_mux_redirect_and_ssh_config`:** a denied `bssh mux`, a foreign mux socket in `exec`, `run`, `ping` and MCP, file redirections in scripts and four `--ssh-config` detours all exit `77` without a write; a listed address still reaches ssh.

Checked by hand:

- **Web app:** `bview` with accessibility rules found `0` unique bugs at 1440×900 and on iPhone 15 (390×844) for the locked page, the terminal and the open drawer, and for the second key page on iPhone 15. With the drawer scrolled, it reports buttons that are cut off under the drawer's header; a hit test showed that the covered part cannot be clicked.
- **Real Chrome with a virtual authenticator:** passkey enrolment and unlock; a typed character drawn in `3 ms` on a link with `400 ms` delay; nothing drawn at a password prompt; `vi` intact.
- **Relay:** 30 MB through the relay with the same hash, 20 parallel commands, reconnect after a hub restart.
- **Versions:** a Slice 2 client with a Slice 1 daemon and the reverse. An older daemon gets no stdin, and the client says so.
- **Linux:** the new C functions compile without warnings and refuse symlinks in a container.

**Not tested:** a real iPhone with Face ID, a real public address with Caddy, and the full program on a real Linux host.

Also fixed: a port tunnel kept a stream open for good when its connection died while the local program stayed connected; clients that opened the same session name at the same moment could start two shells.

## v1.1 Slice 1 Verification (Release Build, Loopback on One Mac)

New torture checks (23 is `hard_timeout_remote_and_client`, added after Slice 4):

- **24 `known_hosts_pin_mitm_and_rotation`:** first use pins the key (`0600`); strict mode refuses unknown hosts; a changed key and a missing key are refused with a warning and exit code `1`; `known-hosts remove` allows a new pin.
- **25 `pty_byte_offset_resume`:** 6 connection drops in the middle of 55 KB of output; the collected bytes equal the session byte for byte. Slowest resume `0.5 ms` on a quiet machine, `8.5 ms` with tests running beside it.
- **26 `offload_pull_and_cp_parity`:** none of 10 platform or secret files were sent; the second run kept its cache and sent 1 file; the artifact's SHA-256 matched; a timeout gave exit `124` and left no process; a 2.5 MB copy came back identical, and a one-byte change sent 1 of 3 chunks.
- **27 `self_upgrade_staged_and_guarded`:** a binary for another OS was refused; `--dry-run` changed nothing; a daemon with an open shell kept running; a real daemon process was replaced and answered again in under `0.1 s` with the same process ID.

Checked by hand with separate processes: `bssh shell` on a real terminal behind a proxy that was cut six times (3,000 lines, all in order), `--via-ssh` and `tunnel_ssh` through a private `sshd`, 0.1 clients with a 1.1 daemon and the reverse, and an upgrade of a running 0.1 daemon to 1.1.

**Not tested on a real Linux host:** the Linux half of `pty_shim.c` and the shell steps for 0.1 hosts ran in containers only.

Also fixed: `bssh shell` could report exit code `0` for a shell that ended with another code, and could miss its last output.

## Slice 4 Verification & Loopback Benchmarks (Release Build)

- **Checks & Tests:**
  - `blood check`: `ok`
  - `blood lint`: `0` findings
  - `blood test`: **`25/25` passed** (all Slice 0–3 tests + `fleet.toml`/`@groups`/`SYSINFO` codec & host-placement scoring + sudo policy/workspace-lane/clipboard hygiene + full `22/22` torture suite)
  - `./bssh torture-check --all`: **`22/22` passed**:
    1. `auth_and_exec_fidelity` (`10 ms`) — Ed25519 + X25519 + ChaCha20-Poly1305, exact stdout/stderr & exit codes `0, 1, 42`
    2. `crypto_adversarial_rejection` (`3 ms`) — `7/7` attacks rejected (rogue key, ciphertext flip, AAD flip, handshake replay, frame replay, unauth exec, oversized frame)
    3. `multiplexed_concurrency_10x` (`12 ms`) — 10 parallel streams incl. `1,048,576 B` stdout stream, `0` corruption
    4. `delta_sync_500_and_secret_fence` (`220 ms`) — cold 500/500 (`92 ms`), incremental 2/500 skipping 498 (`28 ms`), `+x` preserved, `--delete`, `0/4` secret leaks
    5. `killswitch_and_bind_guard` (`0 ms`) — `BSSH_OFF=1` bypassed with `0` daemon connections; `0.0.0.0` & `[::]` refused without `--allow-public`
    6. `run_single_flight_remote_filter` (`43 ms`) — 1-flight `--sync` + exec + daemon-side filter: `2,288,916 B -> 1,964 B` (**`99.91%` saved on daemon**), 100% buried errors kept, exit code `3`, `0600` redacted raw log verified
    7. `pty_survives_disconnect_reattach` (`28 ms`) — real PTY survives abrupt TCP drop, scrollback replayed, `BSSH_PERSIST=alive` retained, `bssh kill` reaps cleanly (`0` zombies)
    8. `ssh_config_alias_and_fallback` (`0 ms`) — multi-host temp SSH config (wildcards, `!` negation, first-match-wins), `ControlMaster` fallback argv + `BSSH_OFF=1` verified without touching `~/.ssh/`
    9. `mcp_roundtrip_and_fail_open` (`30 ms`) — MCP tools + `Content-Length` & newline JSON framing + malformed JSON (`-32700`) + `BSSH_OFF=1` fail-open (`0` crashes, `0` private key leaks)
    10. `web_auth_and_origin_rejection` (`0 ms`) — unauthenticated `/api/sessions` & `/ws/pty/...` -> `401`, wrong Bearer token -> `401`, cross-site `Origin: https://evil.example` WS upgrade -> `403`, `--web-listen 0.0.0.0`/`[::]` refused without `--allow-public`, `POST /api/auth` `HttpOnly; SameSite=Strict` cookie flow verified
    11. `web_ws_pty_handoff_and_reconnect` (`20 ms`) — CLI `bssh shell` PTY -> live RFC 6455 WebSocket handoff, scrollback replayed, Ping/Pong ok, abrupt WS drop + fresh WS reconnect (`126 µs`), `WEB_HANDOFF=ok` persisted, JSON resize `132x42` applied, `DELETE /api/sessions/:name` reaped cleanly (`0` zombies)
    12. `pwa_offline_zero_cdn_and_rss` (`24 ms`) — `GET /` (`46,118 B`), `/manifest.webmanifest` (`342 B`), `/icon.svg` (`472 B`) all `200 OK` with **0 external `http://`/`https://` CDN URLs**, standalone idle daemon RSS with `--web-listen` enabled **`4,000 KB` (`3.91 MB`, `< 8 MB` target)**
    13. `zero_flag_defaults_and_did_you_mean` (`67 ms`) — isolated `$BSSH_CONFIG_DIR` live CLI `bssh up` -> zero-flag `status`/`ls`/`exec` -> `bssh shlel` (`Did you mean: bssh shell?`) -> `bssh down` (`0` orphan PIDs) + `zsh`/`bash`/`fish` completions + host/session Levenshtein suggestions verified
    14. `qr_pairing_and_url_scrub` (`1 ms`) — real ISO/IEC 18004 QR v4 (`33x33` UTF-8 half-blocks `▀ ▄ █`), one-time `POST /api/pair` -> `?pair=` auth `200 OK` + `HttpOnly; SameSite=Strict` cookie, replay rejected `401`, bad token `401`, evil `Origin` `403`, `history.replaceState` URL scrubbing verified
    15. `live_dual_subscriber_streaming_and_mobile_qol` (`15 ms`) — simultaneous desktop CLI `bssh attach` + mobile WebSocket subscribers (`attached_clients=2`), live fan-out latency **`86 µs` (`0.09 ms`, `< 5 ms` target)**, Tab + multi-line paste burst delivered to both, all iPhone 15 mobile QOL controls verified with **0 external CDN URLs** and `0` zombies
    16. `service_manifests_doctor_and_zero_arg_mcp` (`8 ms`) — macOS `launchd` plist & Linux `systemd --user` `--dry-run` + `--out` lifecycle verified without touching system dirs, `bssh doctor` passed in **`0 ms`** (`< 50 ms` target), zero-key-arg MCP calls passed with `0` key leaks
    17. `fleet_groups_and_live_telemetry` (`65 ms`) — 3 live local daemons (`node-a`, `node-b`, `node-c`) -> warm `SYSINFO` telemetry **`76 µs`** (`< 2 ms` target, 0 shell spawns), parallel `@linux` fan-out `3/3` + `@vps` `update --dry-run` `2/2` passed
    18. `auto_pick_broker_and_job_cancel` (`98 ms`) — saturated `node-a` (`1/1 max_jobs`) rejects overflow, `auto_pick` + MCP `bssh_pick_host` route straight to idle `node-b`, `bssh cancel` kills & reaps entire process group + nested `sleep` grandchild (`0` zombies)
    19. `per_lane_isolated_workspaces` (`10 ms`) — concurrent `lane-1` & `lane-2` sync & run simultaneously against the same daemon with APFS CoW cloning (`cow_cloned=true/true`) and `0` file cross-contamination
    20. `sudo_policy_guard_enforcement` (`60 ms`) — default-deny when `--allow-sudo` is off, `role=worker` hard-blocked, shell wrappers & chaining metacharacters rejected, root 1-command dry-run allowed, `0` secret echo across all responses
    21. `federated_hub_ws_switch_and_clipboard` (`94 ms`) — Hub (`node-a`) proxies WS straight into `node-b` live PTY -> switches in **`1,040 µs` (`1.04 ms`)** to `node-c` live PTY -> verifies `/api/fleet` (3 nodes), `/api/hosts/:host/exec`, `/api/clip` cross-host sync + raw private-key rejection, and mobile PWA HTML 1-tap switcher + auto-reconnect + `0` external CDN URLs
    22. `encrypted_port_tunnel_roundtrip` (`64 ms`) — 2 concurrent TCP streams (`65,536 B` SHA-256 verified + greeting, full-duplex TCP half-close) multiplexed over 1 ChaCha20-Poly1305 `bssh port` tunnel in `0 ms` + clean teardown

## Footprint & Baseline Benchmarks

- **Release binary size:** `3.8 MB` (no runtime dependencies, full offline iPhone 15 federated PWA + pure-Blood QR encoder embedded)
- **Idle daemon RSS (with `--web-listen` + Federated Hub + Job Broker):** **`4.7 MB` (`4,816 KB`)**
- **Warm native `SYSINFO` telemetry RTT (0 shell spawns):** **`76 µs` (`0.08 ms`)**
- **Federated Hub WS host switch (`node-b` -> `node-c`):** **`1.04 ms` (`1,040 µs`)**
- **Dual-subscriber (CLI + Mobile WS) live streaming latency:** **`86 µs` (`0.09 ms`)** (`< 5 ms` target)
- **`bssh doctor` latency:** **`<1 ms`** (`< 50 ms` target)
- **`bssh ping` (20 authenticated ChaCha20-Poly1305 RTTs):** **`39 µs`** median
- **Content-addressed zstd delta sync (500 files, ~1 MB raw):** **`26 ms`** (`195 B` wire payload, **3.10× faster** than `rsync -a --checksum`)
- **Single-flight `bssh run --sync --filter` (2.06 MB noisy log):** **`99.91–99.92%` wire reduction on daemon**
