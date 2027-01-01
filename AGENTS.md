# AGENTS.md — `bssh`

## Rule #1 — ALWAYS Run `blood guide` First
Before writing or editing Blood code, run:
- `blood guide` (core syntax, 5 laws, workflow)
- `blood guide std` (typed stdlib signatures)
- `blood guide packages`, `blood guide ffi`, `blood guide list` (all 16 compiler topics)

Never guess Rust, Zig, or Go syntax.

## Engineering Skill
Read `../bloodtools/skills/blood-engineering/SKILL.md` (or [bloodtools.bloodpkgs.org/docs/](https://bloodtools.bloodpkgs.org/docs/)) for the full Blood `0.0.30` engineering laws and shipping gate.

## Blood `0.0.30` Hard Laws
- Keep new or edited functions `<= 450` lines with minimal `needs` (convention; only `btest`'s torture suite checks it mechanically, at `<= 500` lines for `fn`/`pub fn` in its own top-level files; prevents cold `--release` OOM).
- Keep `provide { std.sys.Host }` strictly in `main.blood` and `test` blocks — never inside exported library functions.
- `std.os.from_raw` needs `std.os.Libc`. Name it beside `PtyShim` in `needs` for any function that adopts a descriptor from the shim, and for its callers. `main` and the tests provide it.
- Run `blood check && blood lint && blood test` (`0` lint findings) after edits (auto-syncs disk).

## Dogfood Local `bloodtools` (Already on `PATH`)
- `bbrain index --db /tmp/bssh.bbrain.db --repo . --json` then `bbrain query --db /tmp/bssh.bbrain.db "<symbol or concept>" --json` for `< 5 ms` navigation (`bbrain` expands `~/` via `$HOME` and auto-creates parent dirs)
- `bcomp run -- blood test` to compress verbose test/build output before reading it (compresses by default even in non-TTY agent shells; `--raw`/`--verbatim` for raw; `--boundary tool-result` still supported)
- `bsynth scan --repo . --json` for `< 100 ms` race/lock/crash hazard checks before commit
- `bdiff-live claim-check --files <paths> --repo . --json` when checking parallel worktrees
- `bview check <url> --viewports desktop,iphone15 --a11y --json` when modifying the zero-CDN mobile PWA (`web_ui*.blood`)
- `bloodtools doctor` to verify toolchain and installed suite health

## Repo-Specific Notes (`bssh` 1.7.0)
- Sync uses `bsafe` on complete relative paths, including remote deletion. Keep cache lookup after the fence. Never send the private `~/.bssh-sync-cache` index. Keep writes atomic at `0600` and invalidate on device, inode, size, mtime or ctime changes.
- Validate all requested paths against the scan before reading files or subtracting counts. Skip every ASCII case variant of `.git`. Keep sync reads, placement and deletion relative to open directories. Large sync uploads require `CAP_SYNC_BENEATH`. Never fall back to ordinary PUT. Torture check 26 exercises these boundaries.
- Keep `bssh boat ID [-- CMD ...]` ephemeral. Use `boat --no-update exec`, reject SSH policies (77) and honor `BSSH_OFF` (78). Never add lease IDs to the fleet, host pins or telemetry.
- Use `dial_probe` for remote session creation and attach. Restore the 10-second send timeout with `live_pty_socket` for an attached PTY. Checks 4 and 38 and the 1.6 tests cover these contracts.
- The isolated C PTY shim lives in `pty_shim.c` (`Ffi { symbols: ["bssh_pty_*", "bssh_tty_*"] }` in `package.blood`; `bssh_tty_*` is the user's own terminal); keep macOS and Linux PTY behavior intact and run `./bssh torture-check --all --json` (`39/39` torture checks).
- Local terminal (`shell.blood`): raw mode must end on every way out. Return through `run_pty_interactive`, whose `defer` calls `tty_restore`; exit and fatal signals are covered in C. Print status lines only with `shell_notice`, because a raw terminal needs CR LF. Raw mode makes Ctrl-C a plain byte, so call `tty_signals(1)` around anything that blocks without reading the keyboard.
- `bssh_pty_spawn` prepares the shell, its environment and `argv[0]` before `fork()`. Do not allocate, call `setenv` or read the account database in the child: the daemon has threads. Pass an empty shell path through to it; never fill in `/bin/sh` in Blood code.
- The PTY pump works on a snapshot. Look a session up with `find_running_idx` (name and child PID), never by name alone: a session can be killed and reopened under the same name in between. Wake the pump after adding sessions and when stopping. Bound each subscriber and port queue at 64 messages. Disconnect a lagging PTY subscriber immediately. Allow up to 32 brief retries outside the port lock before closing a saturated port stream.
- Connections: production code dials through `dial_host*` / `dial_from_env` (`known_hosts.blood`), which check the pinned host key. `ClientConn.connect` skips that check and is for the loopback test harness only.
- The wire protocol stays compatible with 0.1 in both directions: new frames need a capability bit from the signed handshake (`CAP_*` in `proto.blood`), and new fields go at the end of a message.
- Tests that start a daemon process must pass `--config-dir` (or `BSSH_CONFIG_DIR`) below a temp directory; otherwise the daemon writes a host key into the real config. `./bssh torture-check` needs a fresh `./bssh`: under `blood test`, checks 27 to 30, 32 and 39 skip their command-line parts when no current binary exists, and checks 33 to 37 (`torture_shell.blood`: raw mode, window size, login shell, restarts) skip everything. Shell tests set `HOME` to `quiet_home` so that nobody's own profile runs.
- Check 38 covers silent fleet probes, HTTP timeouts, malformed input, PTY replay and early stderr. Check 21 also verifies remote exit and replay. Check 39 covers inventory, platform selection, async lane sync, log tails and JSON errors. Keep the CLI and MCP on the same preparation path. The aggregate unit test has a 60-second budget for all 39 checks. Individual deadlines still apply.
- Every command that reaches a machine calls the policy fence (`enter_fenced()` in `policy.blood`) before it dials. A new command must do the same, and `BsshError.Policy` must reach `main` so the exit code is `77`. A new way to pick the machine (socket, config file, proxy) must prove which host answers or be refused under a policy; torture check 32 holds the known bypasses.
- Files that `offload --back` writes go through `place_back_file` (`back.blood`), which opens each path component without following symlinks. Never write a remote-named file any other way.
- Keep the twelve fenced paths in check 4 distinct on case-insensitive volumes. Place `.ENV` and `.env` in different directories. The aggregate test prints failed check names and details.
- The web app is `web_ui.blood` (markup), `web_ui_style.blood`, `web_ui_term.blood` (terminal and local echo) and `web_ui_app.blood`. No external requests: torture check 31 enforces it.
- `BSSH_VERSION` (`auth.blood`) and `version` in `package.blood` must match.
- When running commands on non-login remote shells, normalize `PATH` (`sh -c 'export PATH="$HOME/.local/bin:/opt/homebrew/bin:$PATH"; ...'`). Preserve `BSSH_OFF=1` scoping (`boat`, `exec`, `up`, `run`, `ping`, `offload`, `cp`, `pull`, `upgrade`, `mirror`, `agent-connect` exit `78`; `status` and `doctor` still run).
- Telemetry: `main` records one `btelemetry` event per finished call and counts stdout in `CountedStdio`, so write stdout only through `std.sys.Stdio`. Add a new subcommand to `telemetry_cmd` as a constant and never pass arguments or host names as labels; anything else is `host-shorthand`. `cli_telemetry_bssh` checks the release binary. Keep a warm `status` below 5 ms with recording on.
- Stay 100% public-repo safe: never commit personal usernames, private hostnames, IP addresses, SSH private keys, tokens, or client names. Never touch `logo/` or `LICENSE`.

Build with `blood build --release -o bssh` before the release test run. The `cli_contract_bssh` test exercises that binary when present. It checks `--help` and an unknown flag on every subcommand.
