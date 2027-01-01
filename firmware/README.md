# Firmware

Native Linux 4.4.302 and BusyBox 1.36.1 Hush for the original RP2040 Pico W (264 KiB SRAM, 2 MiB flash). Each UF2 includes the kernel, flash XIP filesystem, recovery initramfs, boot2, RP2040 startup and DTB.

| Release | Repository UF2 | Size | Release notes |
| :--- | :--- | ---: | :--- |
| v1.1 | [pico-w-linux-v7-lowram.uf2](pico-w-linux-v7-lowram.uf2) | 1,534,976 B | [v1.1](../docs/releases/v7-lowram.md) |
| v1.0 (recovery) | [pico-w-linux-v6-lowram.uf2](pico-w-linux-v6-lowram.uf2) | 1,511,424 B | [v1.0](../docs/releases/v6-lowram.md) |

The historical internal build names and release identifiers are documented in the [release index](../docs/README.md#releases-and-verification).

## Checksums and provenance

```text
22477545ca5ab31254b7a3f8d5696e33d019de5d3cc0e6cc86c2a63371650956  pico-w-linux-v7-lowram.uf2
6cf6641f791c939f701541836c3788e133e4661661efc90a5aa5fd86d6fb29d1  pico-w-linux-v6-lowram.uf2
```

[SHA256SUMS](SHA256SUMS) · [v1.1 exact build provenance](provenance-v7.json) · [v1.0 exact build provenance](provenance.json)

- **v1.1:** The exact public image physically booted on 2027-01-01 UTC. BusyBox listed 38 applets; bounded pipeline, command substitution, shell loop, USB CDC, procfs and ADC tests passed. Physical `df` returned an empty mount-table result. The memory-reporting child measured 196 KiB managed, 36 KiB free / 32 KiB available, versus 20 KiB free / 16 KiB available in the historical v1.0 hardware test. All eight exact v1.1 model suites and ELF/Thumb-1/bFLT/boot2/DTB/UF2 checks passed. The model measured 56 KiB idle free; memory-reporting child 32 KiB free / 28 KiB available; full-suite minimum 28 KiB free. Model `uname -a` NOFORK stack headroom reached 108 bytes. [Detailed hardware and model results](../emulation/RESULTS-v7.md)
- **v1.0:** A historical same-code image booted an unmodified Pico W with BusyBox Hush PID 1, USB CDC and ADC. The public image is a clean source rebuild with generic UTC metadata instead of local host identity; its hash differs. It passed exact native/structural verification and 14/14 core model checks, with seven native exec calls, immutable XIP flash, 196 KiB managed RAM and no panic in that model run. **The public v1.0 image was not itself physically flashed.** [v1.0 model results](../emulation/RESULTS.md) · [v1.0 corresponding source commit](https://github.com/srhs1723/pico-w-linux/tree/v1.0)

Both releases retain their source, build inputs, licenses and evidence. v1.1 uses the fifth cumulative kernel patch and expanded BusyBox configuration.

## Rebuild

The [full build recipe](../README.md#source-and-build) rebuilds the current v1.1 source and userspace from pinned archives. For a faster kernel-only rebuild with corresponding reference userspace:

```sh
bash kernel-port/prepare.sh
REFERENCE_PAYLOADS=1 bash kernel-port/build.sh

python3 board/build.py \
  --kernel-elf build/kernel/vmlinux \
  --kernel-xip build/kernel/arch/arm/boot/xipImage \
  --busybox-bflt userspace/reference/busybox.bflt \
  --output build/pico-w-linux.uf2 --cross-compile arm-none-eabi-
```

Use the v1.0 source commit above to reproduce that release. Build from a case-sensitive POSIX filesystem; see [kernel toolchain](../kernel-port/TOOLCHAIN.md), [userspace](../userspace/README.md) and [board packaging](../board/README.md). These scripts do not flash hardware.

## Limitations

Back up existing board firmware/data before installing. This is offline experimental firmware on an EOL kernel, without Wi-Fi, Bluetooth, persistent user storage or full POSIX support. RAMFS is volatile. Complex concurrent pipelines can exhaust SRAM; v1.1 bounded two-stage cases passed, but three-stage pipeline OOM was observed in the model. Physical ADC values are raw, not calibrated or equivalent to modeled ADC results.
