# bssh Status

- **Toolchain:** Blood `0.0.23` (pure stdlib, zero external dependencies, `1.4 MB` release binary)
- **Status:** **Slice 0 Complete** — encrypted Ed25519 + X25519 + ChaCha20-Poly1305 daemon, persistent mux `bssh exec`, `bssh ping`, `bssh keygen`, content-addressed zstd `bssh sync`, and `bssh torture-check` all implemented, verified, and benchmarked on `main`.

## Milestones

| Milestone | Status | Notes |
|---|---|---|
| Repo bootstrap & architecture | Done | Standalone Blood package + `DESIGN.md` / `PLAN.md` |
| **Slice 0:** Encrypted Ed25519 daemon + `bssh exec` + `bssh sync` + security torture | **Done** | `blood check` ok, `0` lint findings, `12/12` tests passing, `5/5` torture suite (`7/7` adversarial crypto rejections), `3.22 MB` idle daemon RSS |
| **Slice 1:** `bssh run` (sync+exec+remote-filter) + persistent PTY `attach` + SSH fallback + `bssh mcp` | Next | Single-flight agent execution + survivable terminal sessions |
| **Slice 2:** Mobile PWA WebTerminal bridge | Planned | Token/passkey-gated VPN-only mobile attach to live desktop/fleet sessions |

## Slice 0 Verification & Loopback Benchmarks (Release Build)

- **Checks & Tests:**
  - `blood check`: `ok`
  - `blood lint`: `0` findings
  - `blood test`: `12/12` passed (including real `ssh-keygen -t ed25519` interop and live persistent Unix-socket mux reuse)
  - `./bssh torture-check --all`: **`5/5` passed** (`auth_and_exec_fidelity`, `crypto_adversarial_rejection` `7/7`, `multiplexed_concurrency_10x` incl. 1 MiB stdout stream, `delta_sync_500_and_secret_fence` with `0` secret leaks, `killswitch_and_bind_guard`)
- **Memory & Footprint:**
  - Release binary size: `1.4 MB`
  - Daemon idle RSS: **`3.22 MB`** (`<5 MB` target)
- **Loopback Latency:**
  - `bssh ping` (20 authenticated ChaCha20-Poly1305 RTTs): **`39 µs`** median (`29 µs` min, `48 µs` avg, `197 µs` p95)
  - `bssh exec` (`/usr/bin/true`, 10x runs): **`1.28 ms`** (`1,276 µs`) warm mux wire median / `4.13 ms` warm CLI wall median (`3.67 ms` min); `5.51 ms` cold CLI wall median (`1.20 ms` wire)
- **Content-Addressed Zstd Delta Sync (500 files, ~1 MB raw):**
  - Cold `bssh sync` (500/500 files): **`75 ms`** (`78.99 ms` CLI wall, `2,258 B` compressed wire payload) vs `cp -R` (`126.90 ms`) and `rsync -a` (`136.26 ms`)
  - Incremental 2-file delta `bssh sync` (2 transferred, 498 skipped, `1,001,868 B` saved): **`26 ms`** (`30.84 ms` CLI wall, `195 B` wire payload) — **2.56× faster** than cold `bssh sync`, **3.10× faster** than `rsync -a --checksum` (`95.66 ms`), and **4.11× faster** than `cp -R` (`126.90 ms`)
