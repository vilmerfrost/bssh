<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bssh" height="56">
</picture>

bssh runs commands on your other machines and copies changed files to them over an encrypted connection, written in [Blood](https://blood-lang.org). It uses the Ed25519 SSH keys you already have, and needs its own daemon on the other machine.

Early work: bssh doesn't check that it reached the right machine, which `ssh` does with `known_hosts`. Only use it on localhost or a VPN you trust, and keep `ssh` installed.

## Round trips

How many times a message has to reach the other machine and come back before a small command is done. Fewer is better.

<!-- picture -->
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/round-trips-dark.svg">
  <img src="docs/round-trips-light.svg" alt="Round trips to run one command. Open connection: bssh 1, ssh 2. New connection: bssh 4, ssh 9." width="760">
</picture>
<!-- end picture -->

When a round trip takes 100 ms, a command over a new connection takes about 0.4 seconds with bssh and 0.9 with `ssh`. Over an open one it takes about 0.1 and 0.2.

These come from medians of 11 runs of `true` with bssh 0.1.0 and OpenSSH 10.5 on one Mac, through a local proxy that added 50, 100 and 200 ms per round trip. New connections include one round trip for TCP, which the proxy hides. `ssh` also does more while it connects, such as checking the server. [Other measurements](STATUS.md)

## Build

```sh
blood build --release -o bssh    # needs Blood 0.0.23; makes a 1.4 MB binary
```

## Use

On the other machine:

```sh
./bssh daemon --listen "$ADDR" --authorized-keys ~/.ssh/authorized_keys
```

On yours:

```sh
./bssh exec "$ADDR" --key ~/.ssh/id_ed25519 -- uname -a                             # run a command
./bssh exec "$ADDR" --key ~/.ssh/id_ed25519 --mux-sock /tmp/bssh.sock -- uname -a   # same, and keep the connection open
./bssh sync ./project "$ADDR:/srv/project" --key ~/.ssh/id_ed25519                  # send only the files that changed
./bssh ping "$ADDR" --key ~/.ssh/id_ed25519                                         # time the round trip
```

`$ADDR` is the daemon's IP address and port. Host names don't work yet, and neither do keys with a passphrase. `--json` works on `exec`, `sync` and `ping`.

`exec` passes back the command's output and exit code. `sync` leaves out what the folder's `.gitignore` lists, and common secret files such as `.env` and private keys. `BSSH_OFF=1` makes all three stop with exit code 78, so a script can switch to `ssh`.

Next are `bssh run` (sync and run in one go), terminals that stay open while your laptop sleeps, falling back to `ssh`, and tools for coding agents.

[Design](DESIGN.md) · [Plan](PLAN.md) · [Status](STATUS.md)

## License

[MIT](LICENSE).
