# bssh Status

- **Toolchain:** Blood `0.0.23`
- **Status:** Bootstrapped — ready for **Slice 0** (`bssh daemon`, Ed25519 + AEAD framed protocol, speed-of-light `bssh exec`, content-addressed `bssh sync`, and security torture suite).

## Milestones

| Milestone | Status | Notes |
|---|---|---|
| Repo bootstrap & architecture | Done | Standalone Blood package + `DESIGN.md` / `PLAN.md` |
| **Slice 0:** Encrypted Ed25519 daemon + `bssh exec` + `bssh sync` + security torture | Next | Target: `<2 ms` loopback `exec`, `<5 MB` idle RSS, delta sync, 100% crypto rejection tests |
| **Slice 1:** `bssh run` (sync+exec+remote-filter) + persistent PTY `attach` + SSH fallback + `bssh mcp` | Planned | Single-flight agent execution + survivable terminal sessions |
| **Slice 2:** Mobile PWA WebTerminal bridge | Planned | Token/passkey-gated VPN-only mobile attach to live desktop/fleet sessions |
