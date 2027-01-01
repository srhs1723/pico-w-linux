# Pico W Linux V6-lowram firmware

The single released UF2 is a **complete clean source-built** native Linux
4.4.302 image for stock Raspberry Pi Pico W (RP2040, Cortex-M0+,
2 MiB flash, 264 KiB SRAM). It contains the genuine BusyBox 1.36.1
Hush executable, Linux kernel, immutable flash XIP filesystem,
recovery initramfs, boot2, RP2040 startup and DTB.

- Firmware: `pico-w-linux-v6-lowram.uf2` (1,511,424 bytes)
- SHA-256: `6cf6641f791c939f701541836c3788e133e4661661efc90a5aa5fd86d6fb29d1`
- `SHA256SUMS`: check the downloaded file before use.
- `provenance.json`: exact compiler/input/output identities and
  structural, source reconstruction and regression evidence.

This public binary has stable generic UTC build metadata instead of
the historical development-host account name and hostname. It was
built from the complete reconstructed kernel source, fresh uClibc
and BusyBox source, recovery init source, and source-built board
prefix provided in this repository. All exact ELF/Thumb-1/flash/SRAM,
bFLT XIP, FDT and UF2 reconstruction checks passed.

A historical V6-lowram variant was actually flashed to stock Pico W
and booted Linux `armv6ml` with BusyBox Hush PID1, physical ADC, basic
commands and child shell execution. That exact old binary had local
build metadata and is not published. The publicly shipped UTC build
has a different hash. Its own exact RP2040 model regression passed
all 14 core/child/guard checks, with seven native exec calls, immutable
XIP flash, 196 KiB managed RAM and no panic in that core run.
**The public UTC variant has not itself been physically flashed.**

Rebuild from the repository root (on a case-sensitive POSIX
filesystem), with the pinned-compatible ARM toolchain installed:

```sh
bash kernel-port/prepare.sh
bash userspace/build.sh
bash kernel-port/build.sh
python3 board/build.py --kernel-elf build/kernel/vmlinux \
  --kernel-xip build/kernel/arch/arm/boot/xipImage \
  --busybox-bflt build/userspace/busybox.bflt \
  --output build/pico-w-linux.uf2 --cross-compile arm-none-eabi-
```

See the component documentation for source/licenses, exact compiler
versions and independent test commands. These scripts do not flash
hardware. A manual firmware update can replace the Pico's existing
firmware and data, so preserve anything needed first.

This is an EOL-kernel experimental port, not a secure or general-purpose
distribution. No Wi-Fi stack, persistent user filesystem or full POSIX
claim. Concurrent shell pipelines and command substitution can exhaust
the stock SRAM; an extended emulator pipe case produced OOM. Actual
available RAM varies with command history. Physical ADC readings
are not equivalent to modeled ADC results.
