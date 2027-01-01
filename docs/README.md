# Documentation

## Releases and verification

Public version v1.0 corresponds to the historical internal V6-lowram build, and v1.1 to V7-lowram. Release tags use the public version numbers. Firmware file names, checksums and test records remain unchanged.

| Release | Firmware and notes | Evidence |
| :--- | :--- | :--- |
| v1.1 (current) | [Release notes](releases/v7-lowram.md) · [GitHub release](https://github.com/srhs1723/pico-w-linux/releases/tag/v1.1) | [v1.1 model and physical results](../emulation/RESULTS-v7.md) · [Provenance](../firmware/provenance-v7.json) |
| v1.0 (recovery) | [Release notes](releases/v6-lowram.md) · [GitHub release](https://github.com/srhs1723/pico-w-linux/releases/tag/v1.0) | [v1.0 model results](../emulation/RESULTS.md) · [Provenance](../firmware/provenance.json) |

[Firmware files and checksums](../firmware/README.md) · [SHA256SUMS](../firmware/SHA256SUMS). The exact v1.1 public binary was physically tested. For v1.0, a same-code historical binary was physically tested; the public generic-UTC rebuild was verified in the model, not on hardware. v1.0 source is available at tag [v1.0](https://github.com/srhs1723/pico-w-linux/tree/v1.0).

## Build and source

- [Quick start and build commands](../README.md#quick-start)
- [Complete corresponding source and tree verification](../SOURCE-TREES.md) · [Machine-readable tree fingerprints](../source-trees.json)
- [Kernel port, patch series and build](../kernel-port/README.md) · [Toolchain](../kernel-port/TOOLCHAIN.md)
- [Userspace build](../userspace/README.md) · [v1.1 applet profiles and recipes](../userspace/V7-RECIPES.md) · [Userspace validation](../userspace/VALIDATION.md)
- [Board startup, DTB and UF2 packaging](../board/README.md)
- [Host RP2040 model](../emulation/README.md)

The [top-level README](../README.md) describes the current hardware status, known limits, architecture and credits.

## Credits and licenses

This independent hobby port builds on [Linux](https://www.kernel.org/), [BusyBox](https://busybox.net/), [uClibc-ng](https://uclibc-ng.org/) and the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk). Corresponding source and reproducible test evidence are provided.

Original upstream notices are retained: [Linux COPYING](../kernel-port/COPYING), [userspace licenses](../userspace/licenses/), [Pico SDK license](../board/vendor/pico-sdk/LICENSE.TXT), and [original board MIT license](../board/licenses/MIT.txt). This project is not affiliated with or endorsed by Raspberry Pi or the Linux kernel project.
