# Native Linux userspace for original Raspberry Pi Pico W

**Current public release: v1.1 (internal V7-lowram compact, 38 applets).**
Historical v1.0 (internal V6-lowram, 23 applets) remains available.
Internal build profile names, technical filenames and hashes stay unchanged. Exact current and historical model,
hardware, RAM and reproducibility evidence is in [VALIDATION.md](VALIDATION.md).
See [V7-RECIPES.md](V7-RECIPES.md) for the expanded shell and its precise
relocation and memory layout. Stock Pico W RAM/flash and board geometry are
unchanged; the V7 kernel keeps native ARMv6-M Linux, flash XIP BusyBox,
USB CDC and the ADC interface.

This directory contains **genuine source-built BusyBox 1.36.1 Hush**
and uClibc-ng 1.0.48 for ARMv6-M Linux NOMMU, plus original minimal recovery
init/shell. It does not contain a replacement MCU shell standing in for Linux,
CPU emulation or prebuilt Xtensa userland. Linux kernel and RP2040 board support
are prepared/built separately at repository level.

## Build

Use a POSIX filesystem with symlink support (ordinary Linux ext4 works), Bash,
GNU make, patch, tar, Python 3, standard Linux host C tools and an ARM GNU
cross-toolchain supporting Cortex-M0+ / Thumb-1. The physically verified build
used GCC **13.2.1** (Ubuntu package 13.2.rel1-2) and binutils **2.42**.
No host package installation, sudo or board flashing is performed by this script.

From the repository root, after preparing the Linux 4.4.302 source:

```sh
CROSS_COMPILE=arm-none-eabi- JOBS=4 bash userspace/build.sh
```

This checks bundled full upstream source archives, extracts them into
`build/userspace/sources`, applies all corresponding-source patches in their
recorded order, exports exact ARM Linux UAPI headers, builds uClibc and BusyBox
from C/assembly, and uses a strict ELF-to-bFLT converter (no guessed runtime
relocs). It also builds the original tiny recovery init and its CPIO.
Outputs expected by the kernel build:

| Output | Purpose |
|---|---|
| `build/userspace/busybox.bflt` | Flash-backed real BusyBox multicall executable |
| `build/userspace/initramfs.cpio` | Compact recovery initramfs |
| `build/userspace/busybox.elf` | Unstripped ARM ELF and relocation evidence |
| `build/userspace/busybox.bflt.json` | Split flash/RAM format, digest, RAM estimate |
| `build/userspace/recovery-manifest.json` | Recovery format and CPIO checksum |
| `build/userspace/SHA256SUMS` | Output checksums |

Environment overrides: `KERNEL_SRC` (otherwise
`build/linux-4.4.302-rp2040`), `BUILD_DIR` (otherwise `build/userspace`),
`CROSS_COMPILE` (prefix, optionally absolute path), `JOBS`,
`SOURCE_DATE_EPOCH`, and `BUSYBOX_PROFILE`. Use a separate empty build
directory to rebuild from scratch; existing source trees are never deleted
automatically. Inside the repository, build output must be under `build/`
rather than a tracked source or reference directory.

| BUSYBOX_PROFILE | Config | Verified reference |
|---|---|---|
| `v7-compact` (default) | `configs/busybox.config` | `reference/busybox.bflt` |
| `v6-lowram` | `configs/busybox-v6-lowram.config` | `reference/busybox-v6-lowram.bflt` |

To rebuild the historical V6 userspace without changing tracked configs:

```sh
BUSYBOX_PROFILE=v6-lowram BUILD_DIR="$PWD/build/userspace-v6" \
  CROSS_COMPILE=arm-none-eabi- JOBS=4 bash userspace/build.sh
```

This selects the historical **userspace** profile, not a historical kernel.
For the exact V6 source and kernel configuration use commit
`eb92c93603b4e73781d469c33bd78842014f5735`.
`bash userspace/build.sh recovery` builds only the tiny recovery CPIO without
requiring any libc or Linux header export.

The script sets a deterministic UTC build timestamp by default.
The physically booted historical V6 BusyBox had a local-time build banner.
An independent source build may differ in digest due to the timestamp, compiler,
linker or toolchain version. The exact tested reference blobs are supplied at
`reference/` with SHA256 checksums; never confuse a new build with the
particular physically tested binary. Full corresponding sources are bundled.

## Native BusyBox details

The complete upstream BusyBox and uClibc archives are in `upstream/`;
`upstream/SOURCES.txt` and `SHA256SUMS` record their origin and exact hashes.
The build uses the genuine upstream Hush parser, multicall applet dispatcher,
and real Linux EABI syscall wrappers. Modifications are limited to these
source patches, in build order:

1. uClibc `uclibc-thumb1-split-pic.patch`: precise Thumb-1 clone assembly
   syscall ABI, split-PIC setjmp entry, ARM NOMMU bFLT entry (kernel supplied
   r10 GOT register and actual argc/argv pointers, not an ELF stack), skip ELF
   aux-vector parsing for bFLT, omit unused unwind metadata from Thumb-1
   signal-return assembly while retaining the signal-return syscalls.
2. uClibc `uclibc-dir512.patch`: cap RP2040 directory stream reads at 512
   bytes, enough for the largest 255-byte Linux filename dirent and refill
   correctly. Avoids 8 KiB heap allocation from a 4 KiB st_blksize hint.
3. BusyBox `busybox-integer-printf.patch`: retain genuine string/integer
   printf; reject floating formats on this integer-only build rather than
   falsely computing them.
4. `busybox-pid1-smallram.patch`: 256-byte HFILE chunks; avoid sparse
   descriptor table expansion by duplicating interactive terminal to fd>=10;
   keep direct PID1 shell alive on explicit exit, exec and errexit; reopen
   console after EOF with sleeping retries. Child shell behavior unchanged.
5. `busybox-literal-bracket.patch`: skip needless pathname expansion for
   standalone unmatched literal '[' (same output with/without filename match).
6. `busybox-sharedbuf256.patch`: reduce shared applet scratch buffer from 1024
   to 256 bytes, compile-time guard ls/tail/grep global structures; cat still
   reads the entire input in smaller chunks.

`configs/uclibc.config` and `configs/busybox.config` are the actual default
V7 build settings (personal build paths replaced by build-local values);
`configs/busybox-v6-lowram.config` retains the original V6 selection. Upstream
coalescing malloc arena remains enabled; no replacement or fake syscalls.
The verified BusyBox is revision-4 bFLT GOTPIC, native ARM EABI5
soft-float ABI/Thumb-1. The kernel maps immutable text directly from flash,
initializes r10 and relocates GOT/pointer words in RAM only. The input ELF
linker and strict conversion script in `tools/` reject unsafe relocations and
unsupported section formats.

The default V7 profile adds basename, dirname, mv, rmdir, ln, readlink,
chmod, cut, uniq, tee, sync, printenv, which, cmp and df to the
original 23 applets. Hush gains Bash-compatible brace expansion, LINENO,
getopts, ulimit, execution tracing and times. Its exact flash-backed
BusyBox reference is 129,880 bytes, SHA-256
`5c68804614879ad536a8faa2d1bfabefaaae5e90ada8513e40d7902e76966aa4`.
The 3,072-byte stack is unchanged, with an estimated 8 KiB static
short-argument mapping. See [V7-RECIPES.md](V7-RECIPES.md) for details.

### Historical v1.0 (V6-lowram) profile

23 applet entries: `[`, `[[`, cat, cp, echo, false, free, grep, head, hush,
ls, mkdir, printf, pwd, rm, sh, sleep, tail, test, touch, true, uname, wc.
Hush supports variables, integer arithmetic, loops, conditionals, functions,
redirections, command substitution and pipelines in its actual source;
some multi-process features can run out of RAM on stock hardware.

**Exact physical V6-lowram BusyBox reference:** 116,568 bytes,
SHA-256 `7c65a31c0b4ccc37c971f2e637fda3843cc185c8a99ee6560c8c7fc0a3f7327e`.
113,016 bytes flash text, initialized data 2,976, BSS 1,260, user stack
3,072, 503 GOT entries and 128 RAM-only relocations, no code writes.
Static data/stack mapping estimate 8 KiB for short argv/env, not including
heap, child-process kernel stacks, pipe pages or kernel VFS metadata.

## Recovery initramfs

The original recovery shell in `recovery/` uses Linux SVC#0 EABI syscalls;
no host or target libc. It is dual-link-origin verified position-independent
Thumb-1 bFLT with tiny bounded stack; the archive holds a single executable
inode and three actual CPIO hardlinks /init, /sbin/init, /bin/sh plus
/dev/console and /dev/null. The V6 and V7 kernels mount real BusyBox XIP aliases
on /bin for normal startup; if that mount fails, the recovery shell remains
available. V5 boots this shell directly.

The exact reference CPIO is 4,608 bytes, SHA-256
`0476efcd3612315e79229501c21dd79e91e55bdecf5fba29246360058fc557d7`.
The genuine recovery executable is 3,104 bytes, SHA-256
`a146e97cbd609fe0a3a14495f669a32152569ea5eb8c3c02d40ea0df2bf38759`.
A clean build using the recorded GCC toolchain reproduces this CPIO exactly.
Recovery is intentionally not POSIX-complete: 127-byte input, at most 11
tokens, quoted words/sequence/basic redirection, no variable expansion
or pipelines. This limit does not describe the real BusyBox Hush shell.

## Runtime verification and limitations

The current V7 hardware and independent model results are recorded in
[VALIDATION.md](VALIDATION.md#v11-v7-lowram). Bounded two-stage pipelines and
command substitution physically passed; arbitrary multistage pipelines,
long argument vectors and full POSIX completeness are not established.

### Historical v1.0 (V6) physical tests

The exact V6-lowram image physically booted **native Linux 4.4.302 plus
real BusyBox Hush** on a stock Raspberry Pi Pico W (264 KiB SRAM / 2 MiB
flash, no CPU emulation/external RAM). Actual USB console checks: echo,
uname, PID1 sh, /proc/meminfo, ADC interface, for loop, ls and a child
`/bin/sh -c` execution. Actual memory during cat of /proc/meminfo was
196 KiB managed, 20 KiB free / 16 KiB available. Independent hardware-model
tests covered more commands; those are not additional physical results.
Pipelines and command substitutions requiring concurrent processes remain
unreliable under stock RAM pressure (OOM possible). This is an experimental
port, not a complete or general-purpose stable Linux distribution.

## Licensing / source correspondence

BusyBox is GPL-2.0, uClibc-ng archive retains LGPL-2.1 and file-level notices.
Original recovery code and packaging retain MIT SPDX. Board-specific changes
to third-party code follow the licenses of those components. Cross-build
tooling and Linux linker/converter are GPL-2.0-only project tooling.
Exact original source archives, applied source patches, configurations and
all build/link steps needed to rebuild both shipped payloads are supplied;
a prebuilt-only rootfs or inaccessible private source is not used. License
texts in `licenses/`; the original archives retain every upstream notice.
Toolchain is an external prerequisite rather than separately bundled;
GCC's target runtime members linked into BusyBox retain their GCC license
and Runtime Library Exception notices (see
https://www.gnu.org/licenses/gcc-exception-3.1.html).
