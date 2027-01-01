## Native Linux + BusyBox on stock Pico W

V6-lowram brings a genuine **Linux 4.4.302 ARMv6-M kernel** and BusyBox 1.36.1 Hush to the original RP2040 Pico W using only its stock **264 KiB SRAM / 2 MiB flash**. Kernel and shell instructions execute directly on the MCU using flash XIP for executable text.

### Download

- **pico-w-linux-v6-lowram.uf2** — 1,511,424 bytes (755,712 bytes of flash payload)
- **SHA256SUMS** — verify the download
- **provenance.json** — exact source-rebuild and artifact identities

~~~text
6cf6641f791c939f701541836c3788e133e4661661efc90a5aa5fd86d6fb29d1  pico-w-linux-v6-lowram.uf2
~~~

### Verified

- The historical same-code V6-lowram build booted on a real, unmodified Pico W and reached BusyBox Hush as PID 1 over USB CDC.
- Physical tests exercised Linux uname, procfs, directory listing, shell loops, child sh, command round trips and ADC; Linux managed 196 KiB RAM.
- This exact public UF2 is a clean source rebuild with generic UTC metadata. It passed 14/14 core tests in the functional RP2040 model and independent native ELF, XIP bFLT, boot2, DTB and UF2 checks.
- **The public UF2 has not itself been flashed to physical hardware.**

### Install

Back up board firmware/data. Hold BOOTSEL while reconnecting USB, then copy the UF2 to the RPI-RP2 volume. After CDC enumeration, open the shell with <code>picocom -b 115200 /dev/ttyACM0</code> on Linux (adjust the device name if required).

### Known limits

Experimental, offline-only firmware using an EOL Linux kernel; not production-grade or a complete BusyBox/POSIX system. Wi-Fi/Bluetooth, SMP and persistent user storage are not implemented. RAMFS is volatile. Multiprocess pipes and command substitution may exhaust RAM; the extended model test recorded OOM. ADC values are raw readings.

Complete patched source, pinned source archives, build recipes, licenses and model harness are in the [repository](https://github.com/srhs1723/pico-w-linux).
