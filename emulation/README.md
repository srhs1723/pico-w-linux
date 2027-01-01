# Native RP2040 Linux emulator tests

This is a reproducible, source-only host test harness for the project's real
ARMv6-M Linux 4.4.302 build and its flash-backed BusyBox 1.36.1 Hush userspace.
It uses the pinned version of [rp2040js](https://github.com/wokwi/rp2040js),
not a userspace shell simulator or a replacement for the firmware.

## Run

Requirements: Node.js 18 or newer, npm, the project's built firmware (.uf2 or
combined .bin) and its corresponding unstripped vmlinux. The harness needs no
device, root privileges, USB access, Python packages or cross-toolchain at run
time. The kernel and board build themselves require the toolchain documented
in the repository's build instructions.

From the repository root, after building the kernel and board image:

    cd emulation
    npm ci --ignore-scripts --no-audit --no-fund
    npm test
    npm run boot -- ../build/pico-w-linux.uf2 ../build/kernel/vmlinux

Use the actual paths to your two matching artifacts if they are elsewhere. A
combined raw image works too:

    npm run boot -- ../build/pico-w-linux.bin ../build/kernel/vmlinux

The lockfile pins **rp2040js 1.4.1**, sole production dependency. Its npm
archive SHA-256 is
83328017cf7e503477e8d218cb742d3e843782d795edd175a0b81346c194e56f.
If you have already downloaded that verified tarball, you may seed npm's
cache with npm cache add --offline /path/to/rp2040js-1.4.1.tgz followed by
npm ci --offline --ignore-scripts --no-audit --no-fund.
The exact pinned package was tested using this offline installation route.

The boot script prints the firmware and ELF hashes, individual test verdicts
and a machine-readable RESULT line. Exit status 0 means the selected suite
passed; 1 indicates an assertion, input, model or timeout failure; 2 denotes
recorded out-of-memory/kernel-panic conditions. Use --verbose after the npm
run boot -- separator to show UART/USB log output. Runtime traces are not
included in this source tree.

## What the model verifies

* A stock Pico W's 2 MiB XIP flash window and 264 KiB physical SRAM (the main
  Linux RAM window is 256 KiB; the remaining 8 KiB is the scratch-bank
  space). No external RAM or enlarged emulated flash is substituted.
* Strict, complete RP2040-family UF2 block decoding, exact linked kernel ELF
  LOAD segment bytes, board handoff vectors and firmware payload length.
* A page-aligned XIPFS bFLT from the linked ELF's own blob symbols. The
  revision-4 GOTPIC header, bounded GOT and unique RAM-only relocations are
  checked before boot.
* Real native Thumb instruction execution from the board handoff vector,
  with actual Linux initialization, scheduler, timer, USB CDC transactions,
  and a visible BusyBox startup banner. The first unprivileged userspace PC
  must equal the linked BusyBox flash entry. Private data and stack live in
  SRAM, and the emulated flash digest must remain unchanged.
* Fourteen deterministic shell assertions: variables, for loop, branching,
  integer arithmetic/printf/test, true/false, uname, ls, pwd,
  create/append/cat/remove of a RAM-backed file, /proc/meminfo, modeled ADC,
  actual busybox --help, a native nested /bin/sh -c, and PID 1's exit and
  exec guards. The explicit multicall and nested-shell tests must ALSO see
  the Linux exec syscall; terminal echo alone cannot satisfy an assertion.
* Independent format-parser and shell-output state-machine unit tests. These
  use synthetic data to exercise failure handling and must not be mistaken
  for real firmware boot evidence.

The default core suite is deliberately honest about this kernel's extremely
small RAM budget. Multiprocess pipelines and command substitution are not
certified to work. To run the larger suite as an optional memory-pressure
diagnostic (currently expected to exit nonzero):

    npm run boot:full -- ../build/pico-w-linux.uf2 ../build/kernel/vmlinux

This executes the same first 12 cases and then attempts a real pipe and
command substitution. On the tested public build, it stopped at the first
native pipe with an allocator OOM and only 8 KiB free. It did not pass the
pipeline or proceed to command substitution. The harness deliberately stops
at an OOM and does not imply that the device necessarily suffered a kernel
panic; the RESULT fault field distinguishes the event.

## Model boundaries

The model starts at the actual handoff reset vector, after the physical ROM
and boot2 would have made flash XIP available. It does not emulate that ROM,
flash electrical timing, Wi-Fi radio, CYW43439 firmware or cycle-accurate
hardware timing. ADC is modeled, not a measurement of real voltages. A small
ResetDone adapter models reset release at this layer. It never patches guest
instructions, aliases kernel workqueue behavior or substitutes a fabricated
shell. The unmodified raw bytes are loaded into the model and matched against
the ELF before execution.

See RESULTS.md for aggregate measurements on the exact public source rebuild,
rather than raw traces or private build-host logs. Emulated boot success does
not establish that an arbitrary new build has booted on real hardware.

## License

The test harness is GPL-2.0-only. See licenses/GPL-2.0.txt.
The independent rp2040js dependency preserves its MIT license and copyright
notice in licenses/rp2040js-MIT.txt; npm retrieves the pinned package separately.
