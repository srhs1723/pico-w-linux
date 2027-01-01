# Raspberry Pi Pico W native Linux kernel port

This is the complete source reconstruction for the V6-lowram port of
Linux **4.4.302-pico-w-native-exp** to the stock RP2040 Cortex-M0+.
It is actual single-core ARMv6-M Thumb-1 Linux with a no-MMU XIP kernel,
not an emulator or a Linux-shaped microcontroller shell.

## Contents

- `upstream/`: the complete pinned Linux 4.4.302 source archive, hash,
  original signature material, source attribution, and symlink manifest.
- `patches/`: four cumulative, non-overlapping source patches against that
  archive. The order is recorded in `series`. These are generated from
  the exact built port, not from a hand-picked subset of demonstration code.
- `patches/source-delta.json`: independent byte-level audit of the complete
  native source against upstream: 61 modified files and 18 new files;
  52,290 regular files and 21 symlinks in the resulting tree. Full
  source-content SHA-256:
  `26c458938c855a7c6a760feb0899f292d6693787ae51cd33a808e7f343b58e72`.
- `config/pico-w-v6-lowram.config`: the real final kernel configuration.
  Only the two machine-specific build input paths are replaced by
  relocatable placeholders; `build.sh` resolves them to local inputs.
- `prepare.sh`, `build.sh`, `scripts/`: offline source reconstruction,
  integrity verification, and actual kernel build helpers.
- `COPYING`: original Linux GPLv2 license; retain all upstream per-file
  copyright/attribution/license notices. New kernel-derived changes are
  distributed under GPLv2. See `TOOLCHAIN.md` for compiler provenance.

The four patch groups are native ARMv6-M architecture support,
RP2040 board/clock/interrupt/USB CDC/ADC drivers, small-memory NOMMU
optimization, and a genuine read-only flash XIP filesystem for BusyBox.
The Pico-specific HAL and boot/userland sources are available in their
corresponding project directories.

## Build

Run from the repository root on a normal case-sensitive POSIX filesystem.

```sh
# Unpack the included verified source, apply the full patch series, verify
# every source file and symlink against the source-delta manifest.
bash kernel-port/prepare.sh

# Compile actual BusyBox/uClibc and the compact recovery initramfs from
# their corresponding source. (See the userspace README.)
bash userspace/build.sh

# Build the actual native Linux kernel; no physical device is touched.
CROSS_COMPILE=arm-none-eabi- bash kernel-port/build.sh
```

The result is `build/kernel/vmlinux` and
`build/kernel/arch/arm/boot/xipImage`. Use the repository's board packager
to combine this with the verified RP2040 boot2, hardware handoff and DTB.
A raw kernel XIP image alone is **not** a standalone Pico BOOTSEL UF2.

Optional environment variables:

- `BUILD_DIR`: absolute or relative build output directory (default
  repository `build/`). It must be a POSIX filesystem, not bare exFAT.
- `KERNEL_SRC`: an explicit already-prepared RP2040 kernel source tree.
- `LINUX_ARCHIVE`: explicitly use a local matching upstream archive;
  otherwise the included archive is used, with a pinned HTTPS download
  fallback only if it is missing.
- `JOBS`: positive parallel make job count.
- `CROSS_COMPILE`: exact cross compiler prefix, default `arm-none-eabi-`.
- `REFERENCE_PAYLOADS=1`: build with the exact validated
  `userspace/reference/busybox.bflt` and `initramfs.cpio` bytes instead
  of freshly built userspace artifacts; both hashes are checked.
- `BUSYBOX_BFLT` and `INITRAMFS_CPIO`: explicit alternative payload paths.

The build script uses fixed public-safe UTC metadata
(`KBUILD_BUILD_USER=pico-linux-builder`,
`KBUILD_BUILD_HOST=reproducible`,
`KBUILD_BUILD_VERSION=14`,
`KBUILD_BUILD_TIMESTAMP='Thu Dec 31 13:38:02 UTC 2026'`).
Consequently a sanitized public release has a distinct hash from the
historical physically booted build. Do not equate a clean build's hash
or the emulator's result with a physical hardware test.

## Hardware and memory model

- Native RP2040 ARMv6-M at stock-supported 48 MHz. True Thumb-1 syscall,
  context switch, exception, signal and IRQ paths.
- Flash 2 MiB XIP; 256 KiB primary SRAM used by Linux and 8 KiB scratch
  reserved for startup/ROM. No external memory. No CPU1 Linux SMP.
- Actual RP2040 NVIC, 1 MHz timer/clockevent, USB CDC Linux TTY,
  `/proc/pico_adc`; no Wi-Fi/network stack, block storage or writable
  flash filesystem in this profile.
- Genuine Linux VFS, ramfs/procfs, executable bFLT loader, immutable
  XIPFS storing the actual BusyBox executable. Writable GOT/data/BSS/stack
  live in SRAM; the read-only executable's instructions execute from
  flash. `/bin/sh` is real Hush; there is a compact tiny recovery init
  in the initial RAM filesystem.
- Kernel memory reductions are specific to this tiny fixed UP NOMMU
  profile: reduced page-map/hash/metadata sizes, bounded console and
  directory allocation, smaller per-CPU chunks and one empty reserve
  page, no unused driver/device classes, shared worker pools,
  synchronous reclaim for ramfs/XIP-only storage. Scheduler, allocator,
  IRQs, VFS, and actual system calls remain functional.

**Experimental research port only.** Linux 4.4 is EOL. The stock memory
budget is extremely small; concurrent pipelines/command substitution
can exhaust SRAM. No full POSIX or production-security/stability claim,
and no Wi-Fi support. Do not enable unrelated features indiscriminately
without checking memory and native architecture compatibility.

## Verification scope

Original V6-lowram was physically booted on stock Pico W: actual Linux
uname reported `armv6ml`, BusyBox 1.36.1 Hush ran as PID1, simple shell
commands, files, actual ADC, and one nested child `/bin/sh -c` passed.
During `cat /proc/meminfo` Linux reported 196 KiB managed, 20 KiB free
and 16 KiB available. These are measured values at that moment, not
guaranteed free space. A complete clean sanitized build with identical
source, configuration and reference payload bytes has undergone
strict ELF, Thumb-1 instruction, XIP equivalence and UF2 structural
checks. The sanitized build has distinct generic metadata and needs its
own physical test; the original host identifiers and logs are not
published.
