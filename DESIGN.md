# bssh — Architecture & Design

**Goal:** Build a native Blood (`0.0.25`) remote execution, content-addressed delta sync, and persistent terminal session plane that hits the physical speed of light (`1× RTT + <1 ms`) across multi-machine fleets (macOS, Linux desktops, VPSs, and mobile PWA access) with `<5 MB` idle RAM, reusing existing SSH keys (`~/.ssh/id_ed25519` / `authorized_keys`) and falling back cleanly to stock `ssh` behind `BSSH_OFF=1`.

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
   - Thin stdio JSON-RPC 2.0 server exposing `bssh_offload`, `bssh_exec`, `bssh_sync`, `bssh_run`, and `bssh_hosts` with structured JSON outputs, zero shell-quoting bugs, and `BSSH_OFF=1` kill switch.

---

## v1.1 Additions

1. **Host identity (`auth.blood`, `proto.blood`, `known_hosts.blood`):** The client sets a flag in its hello. The daemon then adds its host key, its capability bits and a signature over the whole handshake transcript to the challenge it sends anyway, so the check costs no round trip. The client verifies this before it authenticates. A pinned host that offers no key is refused too, since an attacker could otherwise pose as a 0.1 daemon. A damaged `known_hosts` line is an error, because skipping it would unpin a host.

2. **PTY resume (`pty.blood`, `shell.blood`):** The 256 KB ring counts every byte ever written. A client reattaches with `(session_id, last_seen_offset)` and gets only what follows, or the whole ring when the offset is too old or belongs to another session. Client and daemon exchange heartbeats, so a silent connection ends on both sides.

3. **File transfer (`transfer.blood`):** The receiver sends the hashes of the chunks it already has, and the sender makes one pass over the file and sends the rest. The receiver rebuilds the file beside the target, compares the SHA-256 of the whole file, syncs it to disk and renames it.

4. **Offload (`offload.blood`):** A list of synced files is kept beside each lane. It is widened before a sync and narrowed after it, so an interrupted run never forgets a file. Only listed files are ever deleted, which is why remote caches survive.

5. **Upgrade and reload (`upgrade.blood`, `node.blood`):** The daemon replaces its own process image with `execv`. The process ID stays the same and no service manager is involved. Each process image has a random boot ID, which tells the client that the new one answers.

6. **SSH tunnels (`known_hosts.blood`):** A tunnelled address is written `ssh+user@host#port/ip:port`. It passes through all code as a normal address and is also the name of the pin. The tunnel is a background `ssh -L` on a loopback port that ends by itself when unused.
