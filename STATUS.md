# bssh Status

- **Toolchain:** Blood `0.0.23` (pure stdlib + portable POSIX `pty_shim.c` for macOS/Linux `openpty`/`TIOCSWINSZ`/native OS telemetry/APFS `clonefile`/process-group teardown, zero external package dependencies, `2.9 MB` release binary)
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

- **Release binary size:** `2.9 MB` (zero external dependencies, full offline iPhone 15 federated PWA + pure-Blood QR encoder embedded)
- **Idle daemon RSS (with `--web-listen` + Federated Hub + Job Broker):** **`3.91 MB` (`4,000 KB`)**
- **Warm native `SYSINFO` telemetry RTT (0 shell spawns):** **`76 µs` (`0.08 ms`)**
- **Federated Hub WS host switch (`node-b` -> `node-c`):** **`1.04 ms` (`1,040 µs`)**
- **Dual-subscriber (CLI + Mobile WS) live streaming latency:** **`86 µs` (`0.09 ms`)** (`< 5 ms` target)
- **`bssh doctor` latency:** **`<1 ms`** (`< 50 ms` target)
- **`bssh ping` (20 authenticated ChaCha20-Poly1305 RTTs):** **`39 µs`** median
- **Content-addressed zstd delta sync (500 files, ~1 MB raw):** **`26 ms`** (`195 B` wire payload, **3.10× faster** than `rsync -a --checksum`)
- **Single-flight `bssh run --sync --filter` (2.06 MB noisy log):** **`99.91–99.92%` wire reduction on daemon**
