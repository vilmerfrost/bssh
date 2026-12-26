# bssh Status

- **Toolchain:** Blood `0.0.23` (pure stdlib + tiny portable POSIX `pty_shim.c` for macOS/Linux `openpty`/`TIOCSWINSZ`, zero external package dependencies, `1.8 MB` release binary)
- **Status:** **Slice 1 Complete** — single-flight `bssh run` (`--sync` + remote daemon-side lossless-error `--filter` + `0600` redacted raw log), persistent survivable daemon-owned PTY sessions (`shell` / `attach` / `ls` / `kill` with `256 KB` scrollback ring buffer and zero zombies), read-only `~/.ssh/config` alias parser + `ControlMaster` SSH fallback (`--fallback-ssh`), and dual-framed stdio JSON-RPC 2.0 `bssh mcp` (`bssh_exec`, `bssh_sync`, `bssh_run`, `bssh_sessions`, `bssh_hosts`) all implemented, verified, and benchmarked on `main`.

## Milestones

| Milestone | Status | Notes |
|---|---|---|
| Repo bootstrap & architecture | Done | Standalone Blood package + `DESIGN.md` / `PLAN.md` |
| **Slice 0:** Encrypted Ed25519 daemon + `bssh exec` + `bssh sync` + security torture | **Done** | `blood check` ok, `0` lint findings, `12/12` tests passing, `5/5` torture suite (`7/7` adversarial crypto rejections), `3.22 MB` idle daemon RSS |
| **Slice 1:** `bssh run` (sync+exec+remote-filter) + persistent PTY `attach` + SSH fallback + `bssh mcp` | **Done** | `blood check` ok, `0` lint findings, `17/17` tests passing, **`9/9` torture suite**, **`99.92%` remote-filter wire savings**, **`6.37 ms` PTY re-attach**, **`3.39 MB` idle daemon RSS** |
| **Slice 2:** Mobile PWA WebTerminal bridge | Next | Token/passkey-gated VPN-only mobile attach to live daemon PTY sessions |

## Slice 1 Verification & Loopback Benchmarks (Release Build)

- **Checks & Tests:**
  - `blood check`: `ok`
  - `blood lint`: `0` findings
  - `blood test`: **`17/17` passed** (unit, interop, mux reuse, remote-filter + secret redaction, scrollback ring wraparound, PTY wire codecs, SSH config parser, dual-framed MCP, and full 9/9 torture suite)
  - `./bssh torture-check --all`: **`9/9` passed**:
    1. `auth_and_exec_fidelity` (`13 ms`) — Ed25519 + X25519 + ChaCha20-Poly1305, exact stdout/stderr & exit codes `0, 1, 42`
    2. `crypto_adversarial_rejection` (`2 ms`) — `7/7` attacks rejected (rogue key, ciphertext flip, AAD flip, handshake replay, frame replay, unauth exec, oversized frame)
    3. `multiplexed_concurrency_10x` (`15 ms`) — 10 parallel streams incl. `1,048,576 B` stdout stream, `0` corruption
    4. `delta_sync_500_and_secret_fence` (`687 ms`) — cold 500/500, incremental 2/500 skipping 498 (`31 ms`), `+x` preserved, `--delete`, `0/4` secret leaks
    5. `killswitch_and_bind_guard` (`0 ms`) — `BSSH_OFF=1` bypassed with `0` daemon connections; `0.0.0.0` & `[::]` refused without `--allow-public`
    6. `run_single_flight_remote_filter` (`37 ms`) — 1-flight `--sync` + exec + daemon-side filter: `2,288,916 B -> 1,964 B` (**`99.91%` saved on daemon**), 100% buried errors/tracebacks/assertions kept, exact exit code `3`, `0600` redacted raw log verified
    7. `pty_survives_disconnect_reattach` (`24 ms`) — real PTY survives abrupt TCP drop, scrollback replayed, `BSSH_PERSIST=alive` retained, `bssh kill` reaps cleanly (`0` zombie processes)
    8. `ssh_config_alias_and_fallback` (`0 ms`) — multi-host temp SSH config (wildcards, `!` negation, first-match-wins), `ControlMaster` fallback argv + `BSSH_OFF=1` verified without touching `~/.ssh/`
    9. `mcp_roundtrip_and_fail_open` (`24 ms`) — all 5 MCP tools + `Content-Length` & newline JSON framing + malformed JSON (`-32700`) + `BSSH_OFF=1` fail-open (`0` crashes, `0` private key leaks)
- **Memory & Footprint:**
  - Release binary size: `1.8 MB`
  - Daemon idle RSS: **`3.39 MB`** (`3,472 KB`, `<5 MB` target)
- **Slice 1 Live Loopback Benchmarks:**
  - Single-flight `bssh run --sync --filter` (2.06 MB raw noisy log with buried errors): **`2,063,849 B -> 1,696 B` (`99.92%` wire reduction on daemon)** in **`47.95 ms`** cold CLI wall (`12 ms` sync, `30 ms` exec+filter) / **`52.38 ms`** warm delta CLI wall (`15 ms` sync, `28 ms` exec+filter)
  - Persistent PTY CLI lifecycle: **`8.48 ms`** open+detach wall, **`6.37 ms`** re-attach + scrollback replay wall, clean `bssh kill` with `0` zombies
  - Live `bssh mcp` CLI stdio roundtrip: dual `Content-Length` + newline JSON-RPC 2.0 verified end-to-end

## Slice 0 Baseline Benchmarks (Retained)

- `bssh ping` (20 authenticated ChaCha20-Poly1305 RTTs): **`39 µs`** median (`29 µs` min, `48 µs` avg, `197 µs` p95)
- `bssh exec` (`/usr/bin/true`, 10x runs): **`1.28 ms`** warm mux wire median / `4.13 ms` warm CLI wall median
- Content-addressed zstd delta sync (500 files, ~1 MB raw): **`26 ms`** (`30.84 ms` CLI wall, `195 B` wire payload) for 2-file incremental delta (**3.10× faster** than `rsync -a --checksum`, **4.11× faster** than `cp -R`)
