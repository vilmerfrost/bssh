# bssh Status

- **Toolchain:** Blood `0.0.23` (pure stdlib + tiny portable POSIX `pty_shim.c` for macOS/Linux `openpty`/`TIOCSWINSZ`/`SIGTERM`, zero external package dependencies, `2.3 MB` release binary)
- **Status:** **Slice 3 Complete (Slices 0 -> 3 Shipped)** — Flagship daily-driver UX (`bssh up`/`down`/`status`, zero-flag `shell`/`attach`/`ls`/`kill`/`exec`/`run`/`ping`, drop-in `ssh`-style host shorthand with `hosts.toml` + `~/.ssh/config` & auto mux reuse, Damerau-Levenshtein "Did you mean?" across subcommands/hosts/sessions, `zsh`/`bash`/`fish` tab completions, `launchd` & `systemd --user` service installer with `--dry-run`/`--out`, `<50 ms` `bssh doctor`, parallel `bssh fleet`), pure-Blood ISO/IEC 18004 QR instant pairing (`bssh qr` + one-time `POST /api/pair` & `?pair=` with `history.replaceState` URL scrub), flagship iPhone 15 live terminal QOL (dual CLI+WS live fan-out in `0.24 ms`, 2-row safe-area toolbar with sticky `Ctrl`/`Esc`/`Tab`/arrows/`/`/`|`/`~`/`-`/`^C`/`^D`/`^R`/`^L`/`Copy`/`Paste`/`Snippets`/`Sessions`, floating `↓ Live` button, live `ms` RTT, `A-`/`A+` font sizing, 0 CDN URLs), and zero-key-arg MCP (`bssh_doctor`, `bssh_fleet`, optional `addr`/`key` via `host` alias or local default) all implemented, verified, and benchmarked on `main`.

## Milestones

| Milestone | Status | Notes |
|---|---|---|
| Repo bootstrap & architecture | Done | Standalone Blood package + `DESIGN.md` / `PLAN.md` |
| **Slice 0:** Encrypted Ed25519 daemon + `bssh exec` + `bssh sync` + security torture | **Done** | `blood check` ok, `0` lint findings, `12/12` tests passing, `5/5` torture suite (`7/7` adversarial crypto rejections), `3.22 MB` idle daemon RSS |
| **Slice 1:** `bssh run` (sync+exec+remote-filter) + persistent PTY `attach` + SSH fallback + `bssh mcp` | **Done** | `blood check` ok, `0` lint findings, `17/17` tests passing, `9/9` torture suite, `99.92%` remote-filter wire savings, `6.37 ms` PTY re-attach, `3.39 MB` idle daemon RSS |
| **Slice 2:** Mobile PWA WebTerminal bridge (iPhone -> live persistent PTY sessions) | **Done** | `blood check` ok, `0` lint findings, `20/20` tests passing, `12/12` torture suite, `150 µs` WS reconnect / `686 µs` CLI->WS handoff, `0` external CDN URLs, `3.58 MB` idle daemon RSS |
| **Slice 3:** Flagship daily-driver UX, iPhone 15 live terminal QOL, QR pairing, completions, service installer & zero-arg MCP | **Done** | `blood check` ok, `0` lint findings, **`23/23` tests passing**, **`16/16` torture suite**, **`239 µs` (`0.24 ms`) dual CLI+WS live fan-out**, **`1 ms` `bssh doctor`**, **`0` external CDN URLs**, **`3.64 MB` (`3,728 KB`) idle daemon RSS** |

## Slice 3 Verification & Loopback Benchmarks (Release Build)

- **Checks & Tests:**
  - `blood check`: `ok`
  - `blood lint`: `0` findings
  - `blood test`: **`23/23` passed** (all Slice 0–2 tests + Damerau-Levenshtein "Did you mean?", ISO/IEC 18004 QR format vectors & UTF-8 half-block rendering, `hosts.toml` + `zsh`/`bash`/`fish` completions + signed pairing tokens, and full `16/16` torture suite)
  - `./bssh torture-check --all`: **`16/16` passed**:
    1. `auth_and_exec_fidelity` (`17 ms`) — Ed25519 + X25519 + ChaCha20-Poly1305, exact stdout/stderr & exit codes `0, 1, 42`
    2. `crypto_adversarial_rejection` (`4 ms`) — `7/7` attacks rejected (rogue key, ciphertext flip, AAD flip, handshake replay, frame replay, unauth exec, oversized frame)
    3. `multiplexed_concurrency_10x` (`23 ms`) — 10 parallel streams incl. `1,048,576 B` stdout stream, `0` corruption
    4. `delta_sync_500_and_secret_fence` (`226 ms`) — cold 500/500 (`99 ms`), incremental 2/500 skipping 498 (`19 ms`), `+x` preserved, `--delete`, `0/4` secret leaks
    5. `killswitch_and_bind_guard` (`0 ms`) — `BSSH_OFF=1` bypassed with `0` daemon connections; `0.0.0.0` & `[::]` refused without `--allow-public`
    6. `run_single_flight_remote_filter` (`49 ms`) — 1-flight `--sync` + exec + daemon-side filter: `2,288,916 B -> 1,964 B` (**`99.91%` saved on daemon**), 100% buried errors kept, exit code `3`, `0600` redacted raw log verified
    7. `pty_survives_disconnect_reattach` (`27 ms`) — real PTY survives abrupt TCP drop, scrollback replayed, `BSSH_PERSIST=alive` retained, `bssh kill` reaps cleanly (`0` zombies)
    8. `ssh_config_alias_and_fallback` (`0 ms`) — multi-host temp SSH config (wildcards, `!` negation, first-match-wins), `ControlMaster` fallback argv + `BSSH_OFF=1` verified without touching `~/.ssh/`
    9. `mcp_roundtrip_and_fail_open` (`33 ms`) — all core MCP tools + `Content-Length` & newline JSON framing + malformed JSON (`-32700`) + `BSSH_OFF=1` fail-open (`0` crashes, `0` private key leaks)
    10. `web_auth_and_origin_rejection` (`3 ms`) — unauthenticated `/api/sessions` & `/ws/pty/...` -> `401`, wrong Bearer token -> `401`, cross-site `Origin: https://evil.example` WS upgrade -> `403`, `--web-listen 0.0.0.0`/`[::]` refused without `--allow-public`, `POST /api/auth` `HttpOnly; SameSite=Strict` cookie flow verified
    11. `web_ws_pty_handoff_and_reconnect` (`27 ms`) — CLI `bssh shell` PTY -> live RFC 6455 WebSocket handoff, scrollback replayed, Ping/Pong ok, abrupt WS drop + fresh WS reconnect (`253 µs`), `WEB_HANDOFF=ok` persisted, JSON resize `132x42` applied, `DELETE /api/sessions/:name` reaped cleanly (`0` zombies)
    12. `pwa_offline_zero_cdn_and_rss` (`32 ms`) — `GET /` (`41,006 B`), `/manifest.webmanifest` (`342 B`), `/icon.svg` (`472 B`) all `200 OK` with **0 external `http://`/`https://` CDN URLs**, standalone idle daemon RSS with `--web-listen` enabled **`3,728 KB` (`3.64 MB`, `< 8 MB` target)**
    13. `zero_flag_defaults_and_did_you_mean` (`72 ms`) — isolated `$BSSH_CONFIG_DIR` live CLI `bssh up` -> zero-flag `status`/`ls`/`exec` -> `bssh shlel` (`Did you mean: bssh shell?`) -> `bssh down` (`0` orphan PIDs) + `zsh`/`bash`/`fish` completions + host/session Levenshtein suggestions verified
    14. `qr_pairing_and_url_scrub` (`0 ms`) — real ISO/IEC 18004 QR v4 (`33x33` UTF-8 half-blocks `▀ ▄ █`), one-time `POST /api/pair` -> `?pair=` auth `200 OK` + `HttpOnly; SameSite=Strict` cookie, replay rejected `401`, bad token `401`, evil `Origin` `403`, `history.replaceState` URL scrubbing verified
    15. `live_dual_subscriber_streaming_and_mobile_qol` (`20 ms`) — simultaneous desktop CLI `bssh attach` + mobile WebSocket subscribers (`attached_clients=2`), live fan-out latency **`239 µs` (`0.24 ms`, `< 5 ms` target)**, Tab + multi-line paste burst delivered to both, all iPhone 15 mobile QOL controls (`Tab`, `Ctrl`, `Esc`, `Copy`, `Paste`, `^R`, `^L`, `Snippets`, `A-`, `A+`, `↓ Live`, `localStorage`) verified with **0 external CDN URLs** and `0` zombies
    16. `service_manifests_doctor_and_zero_arg_mcp` (`11 ms`) — macOS `launchd` plist & Linux `systemd --user` `--dry-run` + `--out` lifecycle verified without touching system dirs, `bssh doctor` passed in **`1 ms`** (`< 50 ms` target), zero-key-arg MCP calls (`bssh_doctor`, `bssh_sessions`, `bssh_run`, `bssh_fleet`) passed with `0` key leaks

## Footprint & Baseline Benchmarks

- **Release binary size:** `2.3 MB` (zero external dependencies, full offline iPhone 15 PWA + pure-Blood QR encoder embedded)
- **Idle daemon RSS (with `--web-listen` enabled):** **`3.64 MB` (`3,728 KB`)**
- **Dual-subscriber (CLI + Mobile WS) live streaming latency:** **`0.24 ms` (`239 µs`)** (`< 5 ms` target)
- **`bssh doctor` latency:** **`1 ms`** (`< 50 ms` target)
- **`bssh ping` (20 authenticated ChaCha20-Poly1305 RTTs):** **`39 µs`** median
- **`bssh exec` (`/usr/bin/true`, 10x runs):** **`1.28 ms`** warm mux wire median / `4.13 ms` warm CLI wall median
- **Content-addressed zstd delta sync (500 files, ~1 MB raw):** **`26 ms`** (`195 B` wire payload, **3.10× faster** than `rsync -a --checksum`)
- **Single-flight `bssh run --sync --filter` (2.06 MB noisy log):** **`99.91–99.92%` wire reduction on daemon**
