# CLAUDE.md — `bssh`

1. **Rule #1 (`blood guide` first):** Run `blood guide`, `blood guide std`, `blood guide packages`, `blood guide ffi`, and `blood guide list` BEFORE writing Blood code. Never guess Rust or Zig syntax.
2. **Read repo conventions:** Follow [AGENTS.md](AGENTS.md) and `../bloodtools/skills/blood-engineering/SKILL.md`.
3. **Dogfood local `bloodtools` on `PATH`:** Actively use `bbrain`, `bcomp run -- ...` (compresses by default even in non-TTY shells; `--raw`/`--verbatim` for raw), `bsynth scan --repo . --json`, `bdiff-live`, `bview` (for `web_ui.blood`), and `bloodtools doctor`.
4. **Blood `0.0.25` laws:** Keep new or edited functions `<= 450` lines with minimal `needs` (convention; only `btest`'s torture suite checks it mechanically, at `<= 500` lines for `fn`/`pub fn` in its own top-level files); keep `provide { std.sys.Host }` in `main.blood` and tests only; preserve `pty_shim.c` FFI compatibility across macOS and Linux; dial production connections only through `dial_host*` / `dial_from_env` so host keys are checked.
5. **Shipping gate:** Pass `blood check && blood lint && blood test` (`0` lint findings) and `./bssh torture-check --all --json` (`27/27`). Stay 100% public-repo safe (zero personal usernames, private hostnames, IPs, SSH keys, tokens, or client names); never touch `logo/` or `LICENSE`.
