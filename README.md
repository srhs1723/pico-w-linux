# Pico W Linux

Native Linux 4.4.302 on the original Raspberry Pi Pico W (RP2040).

[Download v1.0 UF2](https://github.com/srhs1723/pico-w-linux/releases/download/v1.0/pico-w-linux-v6-lowram.uf2) | [SHA256SUMS](https://github.com/srhs1723/pico-w-linux/releases/download/v1.0/SHA256SUMS)

Pico W Linux is an experimental **native port of upstream Linux** to the RP2040. The kernel and BusyBox shell execute directly on the Cortex-M0+ MCU, using only its stock **264 KiB SRAM and 2 MiB flash**. No external RAM, guest CPU emulator, or Linux-like replacement kernel.

## What works

Physical SRAM: 264 KiB. Linux-managed RAM: 196 KiB. On-board flash: 2 MiB.

| Feature | Status |
| :--- | :--- |
| Native Linux / ARMv6-M | Physical hardware verified |
| BusyBox 1.36.1 Hush as PID 1 | Physical hardware verified |
| Interactive USB CDC console, <code>ttyPICO0</code> | Physical hardware verified |
| Procfs, uname, ls, shell loops and child sh | Physical hardware verified |
| RP2040 ADC through <code>/proc/pico_adc</code> | Physical hardware verified |
| Volatile RAMFS, redirection and file creation | Supported |
| SMP, Wi-Fi / Bluetooth, persistent storage | Not implemented |
| Multiprocess pipelines and command substitution | OOM observed |

**Validation:** The historical V6-lowram variant booted a physical, unmodified Pico W. A memory-reporting child measured 20 KiB free / 16 KiB available. The exact public UF2 is a clean same-code source rebuild with generic UTC metadata that passed **14/14 core model checks**; it has not itself been physically flashed. [Hardware and firmware provenance](firmware/README.md) · [Model results](emulation/RESULTS.md).

## Quick start

1. **[Download v1.0 UF2](https://github.com/srhs1723/pico-w-linux/releases/download/v1.0/pico-w-linux-v6-lowram.uf2)** (1,511,424 bytes) and [SHA256SUMS](https://github.com/srhs1723/pico-w-linux/releases/download/v1.0/SHA256SUMS). A [repository copy](firmware/pico-w-linux-v6-lowram.uf2) is also available.
   Verify in the download directory with <code>sha256sum -c SHA256SUMS</code>.
2. Back up any important board firmware or data. Hold **BOOTSEL** while connecting your Pico W and copy the UF2 file to the <code>RPI-RP2</code> volume.
3. Once USB CDC enumerates, open the shell. On Linux, adjust the serial device name if needed:

~~~sh
picocom -b 115200 /dev/ttyACM0
~~~

Press Enter, then try:

~~~sh
uname -a
ls /
cat /proc/meminfo
/bin/sh -c 'echo Hello from native Linux'
cat /proc/pico_adc
~~~

> [!IMPORTANT]
> Original **Pico W / RP2040** only, not Pico 2 / RP2350. This is offline-only experimental firmware using an EOL kernel, not a production distribution. RAMFS is volatile; ADC values are raw. If boot fails, return to BOOTSEL and load a known-good RP2040 firmware.

## Architecture

The port adds ARMv6-M exception/syscall entry, NOMMU/XIP support, low-memory kernel adaptations and RP2040 timer, NVIC, USB and ADC handling to Linux 4.4.302.

Kernel code and BusyBox text execute from flash. Mutable state and stacks stay in SRAM. The source-built bFLT BusyBox shell starts as PID 1; a tiny native fallback remains in initramfs. Core 1 is parked. The host RP2040 model is a development/test tool and is never part of the target firmware.

## Source code

Browse the complete patched trees directly, or rebuild using the pinned upstream archives and patch series. [Source-tree provenance and index verification](SOURCE-TREES.md).

| Directory | Contents |
| :--- | :--- |
| [linux/](linux/) | Complete patched Linux 4.4.302 source |
| [userspace/busybox/](userspace/busybox/) | Patched BusyBox 1.36.1 source |
| [userspace/uclibc-ng/](userspace/uclibc-ng/) | Patched uClibc-ng source |
| [kernel-port/](kernel-port/) | Kernel archive, patches, config and build tools |
| [userspace/](userspace/) | Userspace build, bFLT tools, recovery init and tests |
| [board/](board/) | Boot2, handoff, DTB and UF2 builder/verifier |
| [emulation/](emulation/) | Host model and reproducible acceptance tests |
| [firmware/](firmware/) | Prebuilt UF2, checksums and provenance |

## Build from source

Use a case-sensitive POSIX filesystem. Install GNU make, GCC, Python 3, patch, tar/xz/bzip2, binutils, bc, dtc and an ARM GNU Embedded toolchain. Tested with GCC 13.2.1 / binutils 2.42. See [toolchain details](kernel-port/TOOLCHAIN.md).

~~~sh
bash kernel-port/prepare.sh
bash userspace/build.sh
bash kernel-port/build.sh

python3 board/build.py \
  --kernel-elf build/kernel/vmlinux \
  --kernel-xip build/kernel/arch/arm/boot/xipImage \
  --busybox-bflt build/userspace/busybox.bflt \
  --output build/pico-w-linux.uf2
~~~

<details>
<summary>Faster kernel rebuild using the corresponding reference userspace</summary>

~~~sh
bash kernel-port/prepare.sh
REFERENCE_PAYLOADS=1 bash kernel-port/build.sh

python3 board/build.py \
  --kernel-elf build/kernel/vmlinux \
  --kernel-xip build/kernel/arch/arm/boot/xipImage \
  --busybox-bflt userspace/reference/busybox.bflt \
  --output build/pico-w-linux.uf2
~~~

</details>

The builder verifies native instructions, stock flash/SRAM bounds, embedded XIP bytes, boot2 CRC, DTB and UF2 reconstruction. It never flashes hardware. See the [board build guide](board/README.md), [userspace guide](userspace/README.md) and [model validation](emulation/README.md).

## Credits and licenses

Built on [Linux](https://www.kernel.org/), [BusyBox](https://busybox.net/), [uClibc-ng](https://uclibc-ng.org/) and the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk).

Upstream licenses and corresponding source are preserved: [Linux COPYING](kernel-port/COPYING), [userspace licenses](userspace/licenses/), [Pico SDK license](board/vendor/pico-sdk/LICENSE.TXT), and [original board MIT license](board/licenses/MIT.txt). Independent hobby project, not affiliated with or endorsed by Raspberry Pi or the Linux kernel project.
