# bssh

> **Speed-of-light remote execution, content-addressed delta sync, and persistent terminal sessions in pure Blood (`0.0.23`).**

`bssh` reuses your existing OpenSSH Ed25519 keys (`authorized_keys`) while replacing cold `sshd`/shell startup and multi-round-trip handshakes with a `<5 MB` native Blood daemon, encrypted multiplexed streams, single-flight delta sync, and survivable PTY sessions — with automatic fallback to stock `ssh` (`BSSH_OFF=1`).

## Planned Commands
- `bssh daemon` — tiny `<5 MB` RAM Ed25519 + AEAD encrypted remote daemon
- `bssh exec` — `1× RTT + <1 ms` multiplexed remote command execution
- `bssh sync` — content-addressed compressed delta directory sync
- `bssh run` — single-flight sync + remote exec + remote-side log compression
- `bssh shell` / `bssh attach` — persistent PTY sessions that survive sleep & network switches
- `bssh mcp` — structured stdio JSON-RPC 2.0 MCP server for coding agents

See [DESIGN.md](DESIGN.md), [PLAN.md](PLAN.md), and [STATUS.md](STATUS.md).
