# bssh — Architecture & Design

**Goal:** Build a native Blood (`0.0.23`) remote execution, content-addressed delta sync, and persistent terminal session plane that hits the physical speed of light (`1× RTT + <1 ms`) across multi-machine fleets (macOS, Linux desktops, VPSs, and mobile PWA access) with `<5 MB` idle RAM, reusing existing SSH keys (`~/.ssh/id_ed25519` / `authorized_keys`) and falling back cleanly to stock `ssh` behind `BSSH_OFF=1`.

---

## Core Architecture

1. **Zero-Cold-Boot Daemon (`bssh daemon`):**
   - Tiny native Blood daemon (`<5 MB` idle RSS) listening on localhost / Tailscale / WireGuard interfaces by default (never exposing unauthenticated `0.0.0.0`).
   - Reuses existing `~/.ssh/authorized_keys` (Ed25519 public keys) with mutual challenge-response authentication + per-session AEAD-encrypted framed transport (secure even off VPN).
   - Eliminates `sshd` forks, PAM checks, login shell startup, and 7-round-trip handshakes on every command.

2. **Speed-of-Light Remote Execution (`bssh exec` & `bssh run`):**
   - `bssh exec <host> -- <cmd>`: executes directly over a persistent multiplexed session in `1× RTT + <1 ms`, streaming stdout/stderr/exit code cleanly.
   - `bssh run <host> --sync <dir> --filter -- <cmd>`: single-flight agent super-command — syncs dirty delta -> executes remote command -> optionally filters/compresses noisy output on the remote host before sending over the wire -> returns structured exit code + signal.
   - Universal fallback: transparently falls back to multiplexed `ssh` (`ControlMaster`) for hosts without `bssh daemon`, and `BSSH_OFF=1` always drops straight to stock `ssh`.

3. **Content-Addressed Delta Sync (`bssh sync`):**
   - Computes fast file digests on both ends, diffs manifests in milliseconds, and transfers only changed chunks compressed in a single flight (respecting `.gitignore` and strict secret-file fencing).

4. **Persistent Survivable PTY Sessions (`bssh shell` / `bssh attach`) + Mobile PWA Bridge:**
   - Daemon owns lightweight PTY sessions with ring-buffer scrollback so connections survive laptop sleep, Wi-Fi <-> 5G switches, and multi-device handoff (desktop terminal <-> mobile PWA).
   - Optional local/VPN-bound WebTerminal PWA endpoint (strictly token/passkey authenticated) for phone access directly into live desktop/fleet sessions.

5. **Agent-Native MCP (`bssh mcp`):**
   - Thin stdio JSON-RPC 2.0 server exposing `bssh_exec`, `bssh_sync`, `bssh_run`, and `bssh_hosts` with structured JSON outputs, zero shell-quoting bugs, and `BSSH_OFF=1` kill switch.
