# bssh Status

- **Toolchain:** Blood `0.0.23` (pure stdlib + tiny portable POSIX `pty_shim.c` for macOS/Linux `openpty`/`TIOCSWINSZ`, zero external package dependencies, `2.0 MB` release binary)
- **Status:** **Slice 2 Complete (All Planned Slices 0 -> 2 Shipped)** — built-in pure-Blood HTTP/1.1 + RFC 6455 WebSocket Mobile PWA WebTerminal Bridge (`--web-listen`, `--web-token`, `--web-token-env`) sharing the exact same live daemon `PtyManager` as CLI `bssh shell`/`attach`, strict CSWSH `Origin` validation (`403`), constant-time Bearer / `HttpOnly; SameSite=Strict` cookie / `Sec-WebSocket-Protocol` authentication (`401`), `0.0.0.0`/`[::]` bind guard, and an embedded zero-CDN mobile-first PWA (`/`, `/manifest.webmanifest`, `/icon.svg`) with sticky mobile touch bar and automatic 5G <-> Wi-Fi reconnect all implemented, verified, and benchmarked on `main`.

## Milestones

| Milestone | Status | Notes |
|---|---|---|
| Repo bootstrap & architecture | Done | Standalone Blood package + `DESIGN.md` / `PLAN.md` |
| **Slice 0:** Encrypted Ed25519 daemon + `bssh exec` + `bssh sync` + security torture | **Done** | `blood check` ok, `0` lint findings, `12/12` tests passing, `5/5` torture suite (`7/7` adversarial crypto rejections), `3.22 MB` idle daemon RSS |
| **Slice 1:** `bssh run` (sync+exec+remote-filter) + persistent PTY `attach` + SSH fallback + `bssh mcp` | **Done** | `blood check` ok, `0` lint findings, `17/17` tests passing, `9/9` torture suite, `99.92%` remote-filter wire savings, `6.37 ms` PTY re-attach, `3.39 MB` idle daemon RSS |
| **Slice 2:** Mobile PWA WebTerminal bridge (iPhone -> live persistent PTY sessions) | **Done** | `blood check` ok, `0` lint findings, **`20/20` tests passing**, **`12/12` torture suite**, **`150 µs` WS reconnect / `686 µs` CLI->WS handoff**, **0 external CDN URLs**, **`3.55–3.58 MB` idle daemon RSS with web bridge enabled** |

## Slice 2 Verification & Loopback Benchmarks (Release Build)

- **Checks & Tests:**
  - `blood check`: `ok`
  - `blood lint`: `0` findings
  - `blood test`: **`20/20` passed** (unit, interop, mux reuse, remote-filter + secret redaction, scrollback ring wraparound, PTY wire codecs, SSH config parser, dual-framed MCP, web token/0600 persistence, RFC 6455 SHA-1 accept vector & framing, strict Origin & auth modes, zero-CDN PWA assets, and full `12/12` torture suite)
  - `./bssh torture-check --all`: **`12/12` passed**:
    1. `auth_and_exec_fidelity` (`7 ms`) — Ed25519 + X25519 + ChaCha20-Poly1305, exact stdout/stderr & exit codes `0, 1, 42`
    2. `crypto_adversarial_rejection` (`1 ms`) — `7/7` attacks rejected (rogue key, ciphertext flip, AAD flip, handshake replay, frame replay, unauth exec, oversized frame)
    3. `multiplexed_concurrency_10x` (`5 ms`) — 10 parallel streams incl. `1,048,576 B` stdout stream, `0` corruption
    4. `delta_sync_500_and_secret_fence` (`129 ms`) — cold 500/500 (`57 ms`), incremental 2/500 skipping 498 (`11 ms`), `+x` preserved, `--delete`, `0/4` secret leaks
    5. `killswitch_and_bind_guard` (`0 ms`) — `BSSH_OFF=1` bypassed with `0` daemon connections; `0.0.0.0` & `[::]` refused without `--allow-public`
    6. `run_single_flight_remote_filter` (`25 ms`) — 1-flight `--sync` + exec + daemon-side filter: `2,288,916 B -> 1,964 B` (**`99.91%` saved on daemon**), 100% buried errors/tracebacks/assertions kept, exact exit code `3`, `0600` redacted raw log verified
    7. `pty_survives_disconnect_reattach` (`21 ms`) — real PTY survives abrupt TCP drop, scrollback replayed, `BSSH_PERSIST=alive` retained, `bssh kill` reaps cleanly (`0` zombie processes)
    8. `ssh_config_alias_and_fallback` (`0 ms`) — multi-host temp SSH config (wildcards, `!` negation, first-match-wins), `ControlMaster` fallback argv + `BSSH_OFF=1` verified without touching `~/.ssh/`
    9. `mcp_roundtrip_and_fail_open` (`21 ms`) — all 5 MCP tools + `Content-Length` & newline JSON framing + malformed JSON (`-32700`) + `BSSH_OFF=1` fail-open (`0` crashes, `0` private key leaks)
    10. `web_auth_and_origin_rejection` (`0 ms`) — unauthenticated `/api/sessions` & `/ws/pty/...` -> `401`, wrong Bearer token -> `401`, cross-site `Origin: https://evil.example` WS upgrade -> `403`, `--web-listen 0.0.0.0`/`[::]` refused without `--allow-public`, `POST /api/auth` `HttpOnly; SameSite=Strict` cookie flow verified
    11. `web_ws_pty_handoff_and_reconnect` (`31 ms`) — CLI `bssh shell` PTY -> live RFC 6455 WebSocket handoff (`686 µs`), scrollback replayed, Ping/Pong ok, abrupt WS drop + fresh WS reconnect (`150 µs`), `WEB_HANDOFF=ok` persisted, JSON resize `132x42` applied, `DELETE /api/sessions/:name` reaped cleanly (`0` zombies)
    12. `pwa_offline_zero_cdn_and_rss` (`32 ms`) — `GET /` (`27,010 B`), `/manifest.webmanifest` (`342 B`), `/icon.svg` (`472 B`) all `200 OK` with **0 external `http://`/`https://` CDN URLs**, standalone idle daemon RSS with `--web-listen` enabled **`3,664 KB` (`3.58 MB`, `< 8 MB` target)**
- **Memory & Footprint:**
  - Release binary size: `2.0 MB` (zero external dependencies, full offline PWA embedded)
  - Idle daemon RSS (with `--web-listen` HTTP/WS bridge enabled): **`3.55–3.58 MB`** (`3,632–3,664 KB`, `< 8 MB` Slice 2 target & `< 5 MB` core target)
- **Slice 2 Live Loopback Benchmarks:**
  - CLI `bssh shell` -> Mobile PWA WebSocket live handoff + scrollback replay: **`0.69 ms` (`686 µs`)**
  - Abrupt WS drop -> fresh RFC 6455 WebSocket reconnect + `256 KB` scrollback ring replay: **`0.15 ms` (`150 µs`)**
  - REST lifecycle (`POST /api/auth`, `POST /api/sessions` -> `201`, `GET /api/sessions` -> `200`, `DELETE /api/sessions/:name` -> `200`, unauth -> `401`, cross-site `Origin` -> `403`) verified end-to-end against standalone `./bssh daemon --web-listen`

## Slice 0 & Slice 1 Baseline Benchmarks (Retained)

- `bssh ping` (20 authenticated ChaCha20-Poly1305 RTTs): **`39 µs`** median (`29 µs` min, `48 µs` avg, `197 µs` p95)
- `bssh exec` (`/usr/bin/true`, 10x runs): **`1.28 ms`** warm mux wire median / `4.13 ms` warm CLI wall median
- Content-addressed zstd delta sync (500 files, ~1 MB raw): **`26 ms`** (`30.84 ms` CLI wall, `195 B` wire payload) for 2-file incremental delta (**3.10× faster** than `rsync -a --checksum`, **4.11× faster** than `cp -R`)
- Single-flight `bssh run --sync --filter` (2.06 MB raw noisy log with buried errors): **`2,063,849 B -> 1,696 B` (`99.92%` wire reduction on daemon)** in **`47.95 ms`** cold CLI wall / **`52.38 ms`** warm delta CLI wall
- Persistent PTY CLI lifecycle: **`8.48 ms`** open+detach wall, **`6.37 ms`** re-attach + scrollback replay wall, clean `bssh kill` with `0` zombies
