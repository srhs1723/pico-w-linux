# Userspace validation

## v1.1 (V7-lowram)

The compact V7 profile provides 38 BusyBox applets and expanded Hush features from the unchanged corresponding BusyBox/uClibc source and patches.

Kernel source changes are in the cumulative fifth patch. V7 keeps native ARMv6-M Linux, immutable flash XIP BusyBox and USB CDC/ADC; stock RAM/flash and board geometry are unchanged.

- Model: Exact V7 firmware passed native Thumb-1, ELF, bFLT XIP, DTB and UF2 byte-reconstruction audits, plus exact RP2040 model suites: core 14/14, full 16/16, shell 10/10, files 9/9, compact 11/11, applets 3/3, repeat 13/13 and deep 6/6. Bounded two-stage pipelines and command substitution passed in the model. Three-stage pipelines can still OOM; minimum observed uname -a NOFORK stack headroom was 108 bytes.
- Hardware: Exact public V7 UF2 SHA-256 22477545ca5ab31254b7a3f8d5696e33d019de5d3cc0e6cc86c2a63371650956 physically booted stock Pico W on 2027-01-01 UTC: USB CDC 2e8a:000a, native Linux armv6ml, BusyBox list exactly 38 applets, basename/dirname, two-stage printf to wc pipeline (4 bytes), command substitution, for loop, ADC raw readings, and /proc/meminfo passed. df executed with an empty mount-table result. No panic observed; serial released. This does not establish arbitrary multistage pipelines, calibrated ADC, or general POSIX completeness.
- RAM: Exact compact V7 model: 196 KiB managed, idle 56 KiB free, memory-reporting child 32 KiB free / 28 KiB available, full suite minimum 28 KiB free. These are modeled measurements, not physical results. Actual V7 physical memory-reporting child: 196 KiB managed, 36 KiB free / 32 KiB available, versus V6 physical 20 KiB free / 16 KiB available in the corresponding test.

The V6 claims below are historical. V6 exact source is available at commit `eb92c93603b4e73781d469c33bd78842014f5735`.

## Historical v1.0 (V6-lowram) source export validation

### Clean independent rebuild

A fresh POSIX build directory was populated only from this directory's
bundled source archives, patches, config templates and portable
`build.sh`. No previously compiled uClibc or BusyBox objects were used.
The toolchain was ARM GCC 13.2.1 and GNU binutils 2.42; Linux UAPI headers
were exported from pristine Linux 4.4.302. The entire build completed.

- Both upstream archive SHA-256 checks passed.
- All 13 patched-file instances were byte-identical to their final
  V6-lowram source-tree counterparts.
- uClibc's 182 and BusyBox's 1,077 normalized Kconfig settings were
  identical to the original V6-lowram build, excluding only substituted
  cross-compiler/include-directory paths.
- All recovery code and both actual uClibc/BusyBox source builds completed.
- The rebuilt BusyBox ELF is little-endian ARM EABI5, v6S-M Thumb-1,
  and has no unresolved symbols.
- Strict bFLT conversion passed with 503 GOT slots, 128 checked RAM-only
  relocations and zero text relocations (runtime or baked).
- The generated target applet scratch buffer is exactly 256 bytes;
  declared user stack remains 3,072 bytes.

| File | Bytes | SHA-256 |
|---|---:|---|
| Physically tested BusyBox reference | 116,568 | `7c65a31c0b4ccc37c971f2e637fda3843cc185c8a99ee6560c8c7fc0a3f7327e` |
| Clean source-rebuilt BusyBox | 116,568 | `50d1550c3ebb4791859393676071531028081434ceed2926cd8ecd7da6c8d40b` |
| Physically tested and identically rebuilt recovery CPIO | 4,608 | `0476efcd3612315e79229501c21dd79e91e55bdecf5fba29246360058fc557d7` |
| Identically rebuilt recovery bFLT | 3,104 | `a146e97cbd609fe0a3a14495f669a32152569ea5eb8c3c02d40ea0df2bf38759` |

The two BusyBox bFLT files differ in **exactly eight bytes**. Every
difference is within the printable build-banner timestamp, between
zero-based file offsets 108,292 and 108,302; the original local-time
banner is replaced by a deterministic UTC timestamp. The bFLT header,
all machine instructions, other read-only data, initialized writable data,
GOT and appended relocation table are otherwise byte-identical.

Both BusyBox files have the same exact layout:

- XIP text/read-only area: 113,016 bytes.
- Initialized RAM: 2,976 bytes.
- BSS: 1,260 bytes.
- Declared stack: 3,072 bytes.
- Estimated ordinary short-argument static mapping: 8 KiB
  (excludes dynamic heap, kernel, filesystem and concurrent children).

### Recovery host fixtures

The source export's host-only Linux syscall adapter passed 19 interactive
command cases, 500 generated quoted argument vectors, file overwrite and
append, stdin redirection and `sh -c`. The adapter is not included in the
target executable; the target shell uses actual ARM Linux syscalls.

### Hardware versus build evidence

The supplied reference blobs are exactly those embedded in the physical
V6-lowram image (UF2 SHA-256
`dbc0fa70c747640d69ff448599c30d12937f8eef96405282a793e0f23c817d28`).
That firmware booted native Linux 4.4.302 plus BusyBox Hush PID1 on a stock
RP2040 Pico W, including echo, uname, `/proc/1/stat`, `/proc/meminfo`,
ADC, for-loop, ls, and child sh execution. Parallel pipelines and command
substitution can still run out of available physical SRAM.
The clean build above is separate reproducibility evidence, not an
additional flash or physical-board test.

No private raw logs or development-host paths are included in this report.
