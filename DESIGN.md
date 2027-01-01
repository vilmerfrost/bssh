# bssh — Architecture & Design

**Goal:** Build a native Blood (`0.0.30`) remote execution, content-addressed delta sync, and persistent terminal session plane that hits the physical speed of light (`1× RTT + <1 ms`) across multi-machine fleets (macOS, Linux desktops, VPSs, and mobile PWA access) with `<5 MB` idle RAM, reusing existing SSH keys (`~/.ssh/id_ed25519` / `authorized_keys`) and honoring `BSSH_OFF=1` with exit 78.

---

## Core Architecture

1. **Zero-Cold-Boot Daemon (`bssh daemon`):**
   - Tiny native Blood daemon (`<5 MB` idle RSS) listening on localhost / Tailscale / WireGuard interfaces by default (never exposing unauthenticated `0.0.0.0`).
   - Reuses existing `~/.ssh/authorized_keys` (Ed25519 public keys) with mutual challenge-response authentication + per-session AEAD-encrypted framed transport (secure even off VPN).
   - Eliminates `sshd` forks, PAM checks, login shell startup, and 7-round-trip handshakes on every command.

2. **Speed-of-Light Remote Execution (`bssh exec` & `bssh run`):**
   - `bssh exec <host> -- <cmd>`: executes directly over a persistent multiplexed session in `1× RTT + <1 ms`, streaming stdout/stderr/exit code cleanly.
   - `bssh run <host> --sync <dir> --filter -- <cmd>`: single-flight agent super-command — syncs dirty delta -> executes remote command -> optionally filters/compresses noisy output on the remote host before sending over the wire -> returns structured exit code + signal.
   - SSH fallback is opt-in. `BSSH_OFF=1` stops remote commands before connecting. Boat uses an explicit sandbox ID outside the SSH fleet.

3. **Content-Addressed Delta Sync (`bssh sync`):**
   - Computes fast file digests on both ends, diffs manifests in milliseconds, and transfers only changed chunks compressed in a single flight (respecting `.gitignore` and strict secret-file fencing).
   - The client accepts each requested relative path once and only from its scan. Manifest comparisons, bundle writes and deletion use directory descriptors below the selected root. The daemon skips symlinks and case variants of `.git` during deletion.
   - Above 3 MiB, the signed `CAP_SYNC_BENEATH` capability enables a trailing length-prefixed relative name on PUT open. The existing path field carries the manifest root. Sync reads delta chunks through no-follow descriptors and verifies the new file in a private stage before atomic placement. Regular `cp` keeps its existing path rules.

4. **Persistent Survivable PTY Sessions (`bssh shell` / `bssh attach`) + Mobile PWA Bridge:**
   - Daemon owns lightweight PTY sessions with ring-buffer scrollback so connections survive laptop sleep, Wi-Fi <-> 5G switches, and multi-device handoff (desktop terminal <-> mobile PWA).
   - Optional local/VPN-bound WebTerminal PWA endpoint (strictly token/passkey authenticated) for phone access directly into live desktop/fleet sessions.

5. **Agent-Native MCP (`bssh mcp`):**
   - Thin stdio JSON-RPC 2.0 server exposing `bssh_offload`, `bssh_exec`, `bssh_sync`, `bssh_run`, and `bssh_hosts` with structured JSON outputs, zero shell-quoting bugs, and `BSSH_OFF=1` kill switch.

---

## v1.1 Additions

1. **Host identity (`auth.blood`, `proto.blood`, `known_hosts.blood`):** The client sets a flag in its hello. The daemon then adds its host key, its capability bits and a signature over the whole handshake transcript to the challenge it sends anyway, so the check costs no round trip. The client verifies this before it authenticates. A pinned host that offers no key is refused too, since an attacker could otherwise pose as a 0.1 daemon. A damaged `known_hosts` line is an error, because skipping it would unpin a host.

2. **PTY resume (`pty.blood`, `shell.blood`):** The 256 KB ring counts every byte ever written. A client reattaches with `(session_id, last_seen_offset)` and gets only what follows, or the whole ring when the offset is too old or belongs to another session. Client and daemon exchange heartbeats, so a silent connection ends on both sides. Since 1.5.1 a session that vanished with its daemon is replaced by a fresh one of the same name. The client's terminal is raw, and a signal handler writes window changes to a pipe that the client polls next to the socket, so a resize never waits for a timeout.

3. **File transfer (`transfer.blood`):** The receiver sends the hashes of the chunks it already has, and the sender makes one pass over the file and sends the rest. The receiver rebuilds the file beside the target, compares the SHA-256 of the whole file, syncs it to disk and renames it.

4. **Offload (`offload.blood`):** A list of synced files is kept beside each lane. It is widened before a sync and narrowed after it, so an interrupted run never forgets a file. Only listed files are ever deleted, which is why remote caches survive.

5. **Upgrade and reload (`upgrade.blood`, `node.blood`):** The daemon replaces its own process image with `execv`. The process ID stays the same and no service manager is involved. Each process image has a random boot ID, which tells the client that the new one answers.

6. **SSH tunnels (`known_hosts.blood`):** A tunnelled address is written `ssh+user@host#port/ip:port`. It passes through all code as a normal address and is also the name of the pin. The tunnel is a background `ssh -L` on a loopback port that ends by itself when unused.

7. **Stdin (`exec_stdin.blood`):** The client streams stdin in its own frames and keeps at most 1 MiB unacknowledged. The daemon acknowledges what the child has read, so a slow reader slows the client down. The frames need a capability bit; older daemons see the same exec request as before.

8. **Policy fence (`policy.blood`):** A TOML file is read once per process and checked in every command before it dials. Everything fails closed. It runs in the client, so it guards against mistakes, not against a stolen key. What cannot be judged is refused: mux sockets, file redirections in scripts and proxies from `--ssh-config`. For ssh hosts, `ssh -G` says where a name leads, and the checked address is then pinned on the command line without ControlMaster reuse.

9. **Contained `--back` (`back.blood`, `pty_shim.c`):** Files arrive in a private stage directory first. Each one is then moved into the project by walking the path with `openat` and `O_NOFOLLOW`, so a symlink planted locally or remotely cannot redirect a write.

10. **Mirror (`mirror.blood`):** Polling with `lstat` only, comparing inode, size, mtime and ctime. An idle pass reads no file content. Only files this process mirrored are ever deleted.

11. **Reverse relay (`relay.blood`):** A machine registers on a normal bssh connection that it opened itself. The hub gets a loopback port for it and sends whole bssh connections back through the link as byte streams, so every feature works unchanged and the hub still proves its key end to end. The machine ignores any address the hub names and always connects to its own daemon. Slow receivers are not throttled per stream: a stalled reader makes the hub buffer in memory.

12. **Passkeys (`p256.blood`, `webauthn.blood`):** ES256 verification only, in pure Blood, because the standard library has no P-256. Challenges work once, the origin must match the host, and user verification is required. A passkey opens the same session cookie as the web token.

13. **Web app (`web_ui*.blood`, `mission.blood`):** Typed characters are drawn at once and replaced by what the machine echoes. Prediction stops at password prompts and in full-screen programs.
