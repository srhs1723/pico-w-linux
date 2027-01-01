# V7-lowram

## V7-lowram update

The compact V7 profile provides 38 BusyBox applets and expanded Hush features from the unchanged corresponding BusyBox/uClibc source and patches.

Kernel source changes are in the cumulative fifth patch. V7 keeps native ARMv6-M Linux, immutable flash XIP BusyBox and USB CDC/ADC; stock RAM/flash and board geometry are unchanged.

- Model: Exact V7 firmware passed native Thumb-1, ELF, bFLT XIP, DTB and UF2 byte-reconstruction audits, plus exact RP2040 model suites: core 14/14, full 16/16, shell 10/10, files 9/9, compact 11/11, applets 3/3, repeat 13/13 and deep 6/6. Bounded two-stage pipelines and command substitution passed in the model. Three-stage pipelines can still OOM; minimum observed uname -a NOFORK stack headroom was 108 bytes.
- Hardware: Exact public V7 UF2 SHA-256 22477545ca5ab31254b7a3f8d5696e33d019de5d3cc0e6cc86c2a63371650956 physically booted stock Pico W on 2027-01-01 UTC: USB CDC 2e8a:000a, native Linux armv6ml, BusyBox list exactly 38 applets, basename/dirname, two-stage printf to wc pipeline (4 bytes), command substitution, for loop, ADC raw readings, and /proc/meminfo passed. df executed with an empty mount-table result. No panic observed; serial released. This does not establish arbitrary multistage pipelines, calibrated ADC, or general POSIX completeness.
- RAM: Exact compact V7 model: 196 KiB managed, idle 56 KiB free, memory-reporting child 32 KiB free / 28 KiB available, full suite minimum 28 KiB free. These are modeled measurements, not physical results. Actual V7 physical memory-reporting child: 196 KiB managed, 36 KiB free / 32 KiB available, versus V6 physical 20 KiB free / 16 KiB available in the corresponding test.

The V6 claims below are historical. V6 exact source is available at commit `eb92c93603b4e73781d469c33bd78842014f5735`.

- [V7 UF2](../../firmware/pico-w-linux-v7-lowram.uf2) — 1,534,976 bytes, SHA-256 `22477545ca5ab31254b7a3f8d5696e33d019de5d3cc0e6cc86c2a63371650956`.

Exact build inputs: five-patch kernel source, `kernel-port/config/pico-w-v7-lowram.config`, expanded `userspace/configs/busybox.config`, verified reference payload. Historical V6 docs and firmware retained.
