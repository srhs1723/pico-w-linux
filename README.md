# Pico W Linux

An experimental native Linux 4.4.302 port for the original Raspberry Pi Pico W (RP2040, Cortex-M0+). It uses the stock 264 KiB SRAM and 2 MiB flash; no external RAM or CPU emulator.

[Download v1.1 UF2](https://github.com/srhs1723/pico-w-linux/releases/download/v1.1/pico-w-linux-v7-lowram.uf2) · [SHA256SUMS](https://github.com/srhs1723/pico-w-linux/releases/download/v1.1/SHA256SUMS) · [Release notes](docs/releases/v7-lowram.md) · [Documentation](docs/README.md)

## Verified on hardware

The exact public v1.1 image booted on a stock Pico W on 2027-01-01 UTC.

- Native ARMv6-M Linux, USB CDC console (`ttyPICO0`), and BusyBox 1.36.1 Hush as PID 1 with 38 applets.
- Procfs, shell loops, child sh, bounded two-stage pipes, command substitution and raw ADC readings.
- **196 KiB managed RAM; 36 KiB free / 32 KiB available** during the physical memory-reporting child.

Kernel and BusyBox executable text run directly from flash (XIP); mutable state and stacks use SRAM. Core 1 is parked, and a tiny recovery init remains in initramfs.

[Physical verification, model tests and v1.0 comparison](firmware/README.md)

## Quick start

1. Download the UF2 and checksum above; verify using `sha256sum -c SHA256SUMS`. A [repository copy](firmware/pico-w-linux-v7-lowram.uf2) is available.
2. Back up existing board data. Hold **BOOTSEL** while connecting USB and copy the UF2 to `RPI-RP2`.
3. After CDC enumeration, open the Linux serial console (adjust device name if needed):

   ```sh
   picocom -b 115200 /dev/ttyACM0
   ```

Press Enter and try:

```sh
uname -a
ls /
cat /proc/meminfo
/bin/sh -c 'echo Hello from native Linux'
cat /proc/pico_adc
```

If boot fails, return to BOOTSEL and load known-good firmware. The [v1.0 recovery release](https://github.com/srhs1723/pico-w-linux/releases/tag/v1.0) remains available.

## Limits

Original Pico W / RP2040 only, not Pico 2 / RP2350. Wi-Fi, Bluetooth, SMP and persistent storage are not implemented; RAMFS is volatile. Multistage pipelines can exhaust SRAM, ADC values are uncalibrated, and full POSIX compatibility is not established. This offline experimental port uses an end-of-life kernel; it is not a production distribution. See [test results and known limits](emulation/RESULTS-v7.md).

## Source and build

Browse the complete patched [Linux](linux/), [BusyBox](userspace/busybox/) and [uClibc-ng](userspace/uclibc-ng/) trees. Pinned archives, patch series, configs, tools and licenses are included. v1.1 adds a fifth kernel patch and expands the BusyBox configuration while retaining the corresponding userspace source. [Source provenance](SOURCE-TREES.md)

Build on a case-sensitive POSIX filesystem with the dependencies in the [toolchain guide](kernel-port/TOOLCHAIN.md) (tested GCC 13.2.1 / binutils 2.42):

```sh
bash kernel-port/prepare.sh
bash userspace/build.sh
bash kernel-port/build.sh

python3 board/build.py \
  --kernel-elf build/kernel/vmlinux \
  --kernel-xip build/kernel/arch/arm/boot/xipImage \
  --busybox-bflt build/userspace/busybox.bflt \
  --output build/pico-w-linux.uf2
```

The builder verifies native instructions and flash/SRAM, XIP, boot2, DTB and UF2 integrity. It never flashes hardware. [Faster kernel-only rebuild](firmware/README.md#rebuild) · [Board, userspace and model guides](docs/README.md)

## Credits

Based on Linux, BusyBox, uClibc-ng and the Raspberry Pi Pico SDK. [Upstream credits and licenses](docs/README.md#credits-and-licenses). Not affiliated with or endorsed by Raspberry Pi or the Linux kernel project.
