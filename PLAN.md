# bssh — Master Execution Plan (Slice 0 -> Slice 2, v1.1)

> **Purpose:** Self-contained, agent-executable build plan for `bssh` so any fresh session can pick up the next slice immediately.
>
> **Companion docs:** [DESIGN.md](DESIGN.md) · [STATUS.md](STATUS.md)

---

## Non-Negotiable Rules (Every Slice)
1. **Security first:** Default bind to `127.0.0.1` (or explicit private/VPN interface), NEVER unauthenticated `0.0.0.0`. Authenticate every session with real Ed25519 challenge-response against `authorized_keys` + AEAD encrypted frames (`ChaCha20-Poly1305` / `AES-256-GCM`).
2. **Speed of light:** Persistent multiplexed sessions executing commands in `1× RTT + <1 ms` with `<5 MB` idle daemon RSS on macOS & Linux.
3. **Instant kill switch:** `BSSH_OFF=1` bypasses the Blood daemon and falls back cleanly to stock `ssh` (or clean opt-out exit).
4. **Public-repo hygiene:** Zero private hostnames, IP addresses, personal usernames, keys, or secrets committed anywhere in the repo.

---

## Slice 0 — Encrypted Ed25519 Daemon, Speed-of-Light `exec`, Delta `sync` & Benchmarks (NEXT)
**Goal:** Build the core pure-Blood `bssh` binary (`daemon`, `exec`, `sync`, `ping`, `keygen` for test fixtures, `torture-check`) with real Ed25519 challenge-response auth (reading standard OpenSSH `ssh-ed25519` public keys & private keys / PEM), AEAD-encrypted framed transport, persistent connection pooling, content-addressed delta sync, and live loopback benchmarks proving massive speedup vs cold `ssh` and `rsync`.

### 0.1 Crypto Auth & Encrypted Framed Transport (`proto.blood`, `auth.blood`)
- Implement clean binary framed protocol (`magic`, `version`, `stream_id`, `frame_type`, `length`, `payload`) over TCP/Unix sockets with AEAD encryption (ephemeral X25519 key exchange + HKDF + ChaCha20-Poly1305 / AES-GCM via Blood `pkg/crypto`!).
- Implement Ed25519 challenge-response authentication compatible with standard OpenSSH `authorized_keys` (`ssh-ed25519 AAAA...`) and Ed25519 private keys (plus test keypair generation).
- Strictly reject unauthenticated frames, tampered ciphertexts, replayed nonces, and unauthorized keys!

### 0.2 Low-RAM Daemon & Persistent Multiplexed `exec` (`daemon.blood`, `client.blood`)
- `bssh daemon --listen 127.0.0.1:PORT --authorized-keys PATH [--allow-cmd-root PATH]`
  - Concurrent session handling (`<5 MB` idle RSS), clean graceful shutdown, zero `sshd`/login-shell overhead.
  - Persistent local client mux/agent (`~/.cache/bssh/mux_*.sock` or direct persistent TCP reuse) so repeated `bssh exec` calls reuse the authenticated encrypted channel!
- `bssh exec <addr> [--key PATH] [--cwd PATH] [--timeout-ms N] [--json] -- <cmd> [args...]`
  - Streams stdout/stderr, preserves exact exit code (`0..255`), honors `BSSH_OFF=1`.
- `bssh ping <addr> [--count N] [--json]` — measures exact end-to-end RTT (`µs`/`ms`).

### 0.3 Content-Addressed Delta Sync (`sync.blood`)
- `bssh sync <local_dir> <addr>:<remote_dir> [--key PATH] [--delete] [--dry-run] [--json]`
- Walks local dir (skipping `.git`, secret-fenced files unless explicitly allowed, honoring `.gitignore`), hashes files in parallel, exchanges compact manifest with daemon, and transfers **only changed/new files** compressed in a single flight!
- Proves huge speedup on dirty 2-file updates inside a 500-file repo vs full copy / `rsync`.

### 0.4 Verification, Adversarial Security Torture & Live Benchmarks
- Unit & integration tests (`bssh_tests.blood`, `torture.blood`) proving:
  1. Valid Ed25519 key authenticates & executes commands with exact stdout/stderr/exit code,
  2. Wrong key / tampered ciphertext / replayed challenge / unauthenticated frame -> **100% rejected**,
  3. Concurrent multiplexed `exec` streams (10 parallel commands + large output stream) with zero head-of-line corruption,
  4. `bssh sync` cold sync + 2-file incremental delta sync (transferring ONLY the 2 changed files, preserving modes, atomic temp+rename writes, secret fence verified),
  5. Live loopback latency & memory benchmark (`bssh exec` warm vs cold `ssh` / `bssh sync` delta vs full copy), `blood check`, `blood lint` (`0` findings), `blood test`, `blood build --release -o ./bssh`.

---

## Slice 1 — Single-Flight `bssh run` (Sync+Exec+Remote-Filter), Persistent PTY `attach`, Universal SSH Fallback & `bssh mcp`
- `bssh run <host> --sync <dir> --filter -- <cmd>` (sync + execute + remote-side log compression in 1 flight).
- Persistent daemon-owned PTY sessions (`bssh shell` / `bssh attach` / `bssh ls`) with scrollback ring buffer that survive laptop sleep & network switches.
- Universal `ControlMaster` SSH fallback for hosts without `bssh daemon` + `~/.ssh/config` host alias reader.
- Thin stdio JSON-RPC 2.0 `bssh mcp` (`bssh_exec`, `bssh_sync`, `bssh_run`, `bssh_hosts`).

---

## Slice 2 — Mobile PWA WebTerminal Bridge (iPhone -> Live Desktop/Fleet Sessions)
- Optional VPN/localhost-bound HTTPS/WebSocket bridge inside `bssh daemon` (strictly token/passkey authenticated, never public by default) serving a zero-dependency mobile-first WebTerminal PWA (`Ctrl`/`Esc`/`Tab`/arrow bar, live attach/handoff to persistent desktop PTY sessions, instant 5G <-> Wi-Fi reconnect).

---

## v1.1 — Transport Reliability, Offload & Self-Upgrade
- **v1.1 Slice 1 (done):** host-key pinning, byte-exact PTY resume with auto-reconnect, ssh tunnels, `bssh offload` + `bssh_offload`, `bssh cp` / `bssh pull`, `bssh upgrade`. Results: [STATUS.md](STATUS.md).
- **v1.1 Slice 2 (done):** stdin forwarding, `--policy` fence, contained `offload --back`, `bssh mirror`, reverse relay (`agent-connect`), `pair-phone`, passkeys, new web app with local echo and mission control. Results: [STATUS.md](STATUS.md).
