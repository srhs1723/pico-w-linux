# Native RP2040 Linux emulator tests

A reproducible host test harness for the project's native ARMv6-M Linux
4.4.302 and flash-backed BusyBox 1.36.1 Hush. It executes actual firmware
instructions in pinned [rp2040js](https://github.com/wokwi/rp2040js) 1.4.1,
not a shell simulator or replacement firmware.

## Run

Requirements: Node.js ≥18, npm, matching combined firmware (.uf2 or .bin)
and unstripped `vmlinux`. Running the model needs no device, root/USB access,
Python or cross-toolchain. Build the artifacts using the repository's build
instructions. From the repository root:

```sh
cd emulation
npm ci --ignore-scripts --no-audit --no-fund
npm test
npm run boot -- ../build/pico-w-linux.uf2 ../build/kernel/vmlinux
npm run boot:v7 -- ../build/pico-w-linux.uf2 ../build/kernel/vmlinux
```

Use your actual matching artifact paths; a combined `.bin` also works. The
lockfile pins the sole dependency, rp2040js 1.4.1. Its npm archive SHA-256 is
`83328017cf7e503477e8d218cb742d3e843782d795edd175a0b81346c194e56f`.
For a verified local tarball, `npm cache add --offline /path/to/rp2040js-1.4.1.tgz`
then `npm ci --offline --ignore-scripts --no-audit --no-fund` works too.

| Suite | Scope | Checks |
|---|---|---:|
| `core` (default) | Original V6/V7 shell, procfs, ADC, files, real child exec and PID1 guards | 14 |
| `full` | Core plus real two-stage pipe and command substitution | 16 |
| `shell` | Brace expansion, functions, getopts, LINENO, ulimit, trace, times, child | 10 |
| `files` | basename/dirname, mv, mkdir/rmdir, ln/readlink, chmod | 9 |
| `compact` | cut, uniq, tee, cmp, df header, printenv, which, sync | 11 |
| `applets` | Exact native V7 list of 38 applets | 3 |
| `repeat` | Ten file/child cycles, procfs memory | 13 |
| `deep` | >256-byte getcwd path and cleanup | 6 |

`boot:v7` runs these eight suites in independent boots and requires **82/82**
passing checks (including repeated guard/child checks), no memory fault, and
matching firmware/kernel hashes across runs. Consult [V7 results](RESULTS-v7.md)
and [historical V6 results](RESULTS.md). Run one suite using
`npm run boot -- --suite files firmware.uf2 vmlinux`; add `--only 'basename'`
for one operation plus PID1 guards, `--verbose` for UART/CDC output, or
`--sim-seconds`/`--wall-seconds` to set test deadlines.

V6 fails the optional `full` suite at the first pipe (observed OOM with 8 KiB
free after 12 passing cases); V7 passes it. **Three-stage pipes remain
unsupported on stock SRAM**. `npm run boot -- --suite pipes firmware.uf2
vmlinux` deliberately exercises this limit; exact V7 failed at the three-stage
case after three passing cases, with 4 KiB free. Nonzero remains a genuine
failure, never counted as a pass. `pipe-first` and `subst-first` isolate each
simple native multiprocess operation on a fresh boot.

Each run prints hashes, individual verdicts and a machine-readable `RESULT`
line. Exit 0 means the selected suite passed; 1 denotes other assertion/input/
model/timeout failures; 2 indicates the model stopped at an OOM or kernel panic
condition. `fault` distinguishes allocator OOM from a panic; OOM alone is not
proof of a physical or modeled kernel panic. `REGRESSION` summarizes the eight
V7 boots. `npm test` uses synthetic parser/driver fixtures only, not boot proof.

## What is actually verified

* Stock 2 MiB XIP flash and 264 KiB physical SRAM (256 KiB main Linux RAM,
  8 KiB scratch-bank space); no external RAM or larger flash.
* Strict RP2040-family UF2 block decoding, exact ELF LOAD bytes, firmware
  payload length, board handoff vectors and selected FDT boot profile.
* Page-aligned native XIPFS revision-4 GOTPIC bFLT, bounded GOT and unique
  RAM-only relocations, matched against linked blob symbols.
* Native Thumb instructions, kernel init, scheduler/timer, actual simulated
  USB CDC transactions and Hush banner. First unprivileged PC equals the
  linked flash entry, private data/stack live in SRAM, flash digest is unchanged.
* Real shell operations: variable/loop/branch, arithmetic/printf/test,
  true/false, uname/ls/pwd, RAM file create/append/read/remove, procfs memory,
  modeled ADC, BusyBox identity, child Hush and PID1 exit/exec guards. Exact
  response markers and corresponding native exec/pipe syscall observations
  are required; terminal echo alone cannot satisfy an assertion.
* Stack headroom and free RAM measurements apply only to the tested workload.
  Exact V7's `uname -a` NOFORK path approached 108 bytes headroom; do not infer
  that arbitrary long or concurrent commands are safe. `df` here exercises
  the applet/header, not correct disk-capacity reporting on physical hardware.

## Model boundaries and licenses

The model starts at the handoff reset vector after physical ROM/boot2 would
have enabled XIP. ROM, electrical timing, cycle-accurate hardware timing,
CYW43439 firmware and Wi-Fi are not emulated. The reset-done adapter models
reset release; guest instructions are never patched and shell or workqueue
behavior is not fabricated. ADC values are modeled, not calibrated voltage
measurements. Emulated success does not establish actual physical boot.

Runtime traces and private build-host logs are not in this repository.
Harness code: GPL-2.0-only ([license](licenses/GPL-2.0.txt)). The separately
pinned rp2040js package retains its [MIT license](licenses/rp2040js-MIT.txt).
