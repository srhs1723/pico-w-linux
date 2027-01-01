# Native RP2040 board and UF2 build

This component creates the actual native Pico W firmware, not an emulator
or a replacement kernel. It compiles the generic RP2040 boot2 from the
pinned Raspberry Pi SDK source, the original Cortex-M0+ handoff, and the
USB-only board device tree before appending the already-built native
Linux XIP image. The handoff sets the clocks and UART0 diagnostic at
115200, then starts the ARMv6-M kernel at 0x10001000 in Thumb state.
The Linux USB console and ADC driver are in the kernel port. Boot2 uses
read-only 03h flash mode and does not modify flash protection settings.

## Build and verify

Use Python 3.9+, ARM GNU Embedded GCC and binutils (verified with GCC
13.2.1 and binutils 2.42), and the device-tree compiler (dtc).
From the repository root, after the kernel and userspace build:

```sh
# Source-built payload:
python3 board/build.py \
    --kernel-elf build/kernel/vmlinux \
    --kernel-xip build/kernel/arch/arm/boot/xipImage \
    --busybox-bflt build/userspace/busybox.bflt \
    --output build/pico-w-linux.uf2

python3 board/verify.py \
    --kernel-elf build/kernel/vmlinux \
    --kernel-xip build/kernel/arch/arm/boot/xipImage \
    --busybox-bflt build/userspace/busybox.bflt \
    --raw build/pico-w-linux.bin --uf2 build/pico-w-linux.uf2
```

For the exact corresponding source-rebuildable reference payload used
by `REFERENCE_PAYLOADS=1` in the kernel build, replace
`build/userspace/busybox.bflt` in both commands with
`userspace/reference/busybox.bflt`. Set `CROSS_COMPILE` or
`--cross-compile` to a toolchain prefix if the compiler is not already
in PATH; `--dtc` optionally selects the device-tree compiler.

The builder writes three sibling files: `.bin` (raw flash payload),
`.uf2` (RP2040 family), and `.json` (SHA-256s, memory bounds, embedded
payload details and instruction audit). It refuses to overwrite a
previous candidate, rejects mismatched ELF/XIP or BusyBox inputs, ARM
state or unsupported Thumb instructions in the kernel, invalid ROM
vectors, and flash/SRAM overflow. No command opens a Pico or flashes a
device. The verifier is structural and is not a claim of hardware boot.

The final firmware's immutable flash-resident BusyBox is the default
`/bin/sh` (PID 1); the tiny native fallback is supplied in the kernel
initramfs. The USB device tree retains timer IRQ0, NVIC, SysTick, and
the original Pico W compatibility. It describes 256 KiB main SRAM;
two 4 KiB scratch banks are reserved for startup/core parking. There
is no external RAM. The USB profile deliberately excludes the full
PL011/AMBA/common-clock runtime stack; early UART diagnostics remain
until the genuine Linux ttyPICO0 console takes over.

## Provenance and licensing

`vendor/pico-sdk/` contains only the required, unmodified subset of
Raspberry Pi Pico SDK release 2.2.0; see its license, exact commit,
archive SHA-256 and per-file checksums. The original board C,
assembly, linker, Python and build code is MIT; see
`licenses/MIT.txt`. The board device tree is GPL-2.0-only. Kernel
and BusyBox sources and license details are in their own components.

The physically tested V6-lowram firmware had a freshly reproducible
board prefix of 2,207 bytes, SHA-256
`7033155d2595fc37dda6b7fd0b3dab7091dcc709e8d6f91904934160a5c22452`.
Its boot2 SHA-256 is
`7299078ca15ddbe106b0efe5df43e3eede6e4fcbca0264c0792b9267bb5bca15`
(CRC 0d21ec2c), and the FDT SHA-256 is
`5867acdb6bc536284d4e5775f7fb677a590bc509d7bd935fd69710e8a362a1fd`.
A clean public-metadata source build with the pinned toolchain and
reference userspace produced the exact same board prefix; the
complete sanitized firmware hash can differ because kernel build
metadata is intentionally generic. Physical test and model-test
claims are recorded separately in the project documentation.
