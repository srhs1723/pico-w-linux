#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build RP2040 boot2, native board handoff, DTB and final Linux BusyBox UF2.

No device enumeration/flashing. Requires GNU arm-none-eabi and dtc.
"""

import argparse, json, os, subprocess, sys, tempfile
from pathlib import Path
import verify

BOARD = Path(__file__).resolve().parent
SRC = BOARD / 'src'
SDK = BOARD / 'vendor/pico-sdk'
RP = SDK / 'src/rp2040'
BOOT = RP / 'boot_stage2'
REG = RP / 'hardware_regs/include'

sys.path.insert(0, str(SRC))
import pack_uf2


def vendor_check():
    for line in (SDK / 'SHA256SUMS').read_text().splitlines():
        digest, rel = line.split('  ', 1)
        p = SDK / rel
        verify.req(
            p.resolve().is_relative_to(SDK.resolve())
            and p.is_file()
            and verify.sha(p.read_bytes()) == digest,
            'pinned SDK file differs: ' + rel,
        )


def call(*args, cwd):
    subprocess.run([str(x) for x in args], cwd=cwd, check=True)


def build_prefix(scratch, dtc):
    run = verify.run
    # The original SDK generic 03h boot stage is compiled, linked and
    # checksummed from corresponding source (no prebuilt blob dependency).
    run(
        'gcc',
        '-mcpu=cortex-m0plus',
        '-mthumb',
        '-x',
        'assembler-with-cpp',
        '-I' + str(SRC / 'asm_config'),
        '-I' + str(RP / 'pico_platform/include'),
        '-I' + str(REG),
        '-I' + str(BOOT / 'asminclude'),
        '-DPICO_FLASH_SPI_CLKDIV=4',
        '-c',
        BOOT / 'boot2_generic_03h.S',
        '-o',
        scratch / 'boot2.o',
    )
    run('ld', '-T', BOOT / 'boot_stage2.ld', '-o', scratch / 'boot2.elf', scratch / 'boot2.o')
    run('objcopy', '-O', 'binary', scratch / 'boot2.elf', scratch / 'boot2.raw')
    call(
        sys.executable,
        '-B',
        BOOT / 'pad_checksum',
        scratch / 'boot2.raw',
        scratch / 'boot2-padded.S',
        '-s',
        '0xffffffff',
        cwd=scratch,
    )
    run(
        'gcc',
        '-mcpu=cortex-m0plus',
        '-mthumb',
        '-c',
        scratch / 'boot2-padded.S',
        '-o',
        scratch / 'boot2-padded.o',
    )
    flags = [
        '-mcpu=cortex-m0plus',
        '-mthumb',
        '-Os',
        '-ffreestanding',
        '-fno-builtin',
        '-fno-jump-tables',
        '-fno-unwind-tables',
        '-fno-asynchronous-unwind-tables',
        '-fdata-sections',
        '-ffunction-sections',
        '-Wall',
        '-Wextra',
        '-Werror',
        '-I' + str(SRC),
        '-I' + str(REG),
    ]
    run('gcc', *flags, '-c', SRC / 'rp2040_board.c', '-o', scratch / 'rp2040_board.o')
    run('gcc', *flags, '-c', SRC / 'linux-handoff.S', '-o', scratch / 'linux-handoff.o')
    call(
        dtc,
        '-I',
        'dts',
        '-O',
        'dtb',
        '-o',
        scratch / 'raspberrypi-pico-w.dtb',
        SRC / 'raspberrypi-pico-w.dts',
        cwd=scratch,
    )
    run(
        'objcopy',
        '-I',
        'binary',
        '-O',
        'elf32-littlearm',
        '-B',
        'arm',
        '--rename-section',
        '.data=.dtb,alloc,load,readonly,data,contents',
        scratch / 'raspberrypi-pico-w.dtb',
        scratch / 'dtb.o',
    )
    elf = scratch / 'handoff.elf'
    run(
        'ld',
        '--gc-sections',
        '-T',
        SRC / 'handoff-layout.ld',
        '-Map',
        scratch / 'handoff.map',
        '-o',
        elf,
        scratch / 'boot2-padded.o',
        scratch / 'linux-handoff.o',
        scratch / 'rp2040_board.o',
        scratch / 'dtb.o',
    )
    _, _, loads = verify.elf_meta(elf)
    names = verify.names_from_nm(run('nm', '-n', elf))
    verify.req(
        names.get('__linux_entry_thumb') == verify.KERNEL0 + 1
        and names.get('handoff_vectors') == verify.FLASH0 + 256,
        'handoff symbols mismatch',
    )
    raw = scratch / 'prefix.bin'
    run('objcopy', '-O', 'binary', elf, raw)
    prefix = raw.read_bytes()
    dt = (scratch / 'raspberrypi-pico-w.dtb').read_bytes()
    start = names['__dtb_start'] - verify.FLASH0
    verify.req(
        512 <= len(prefix) <= 4096 and start % 8 == 0 and prefix[start:] == dt,
        'FDT overlaps kernel or prefix mismatch',
    )
    return prefix


def main():
    p = argparse.ArgumentParser(description=__doc__)
    verify.add_args(p)
    p.add_argument('--output', type=Path, required=True, help='.uf2 output path')
    p.add_argument('--dtc', default=os.environ.get('DTC', 'dtc'))
    args = p.parse_args()
    verify.TOOLS = args.cross_compile
    out = args.output.resolve()
    verify.req(out.suffix.lower() == '.uf2', 'output must end with .uf2')
    rawout = out.with_suffix('.bin')
    metaout = out.with_suffix('.json')
    verify.req(
        not any(x.exists() for x in (out, rawout, metaout)),
        'output already exists; choose a new path',
    )
    out.parent.mkdir(parents=True, exist_ok=True)
    vendor_check()
    # All intermediate files are beneath the selected output directory.
    with tempfile.TemporaryDirectory(prefix='.pico-build-', dir=out.parent) as td:
        scratch = Path(td)
        info = verify.verify_kernel(
            args.kernel_elf.resolve(),
            args.kernel_xip.resolve(),
            args.busybox_bflt.resolve(),
            scratch,
        )
        prefix = build_prefix(scratch, args.dtc)
        kernel = args.kernel_xip.read_bytes()
        verify.req(verify.sha(kernel) == info['kernel_xip_sha256'], 'concurrent kernel replacement')
        raw = prefix.ljust(4096, b'\xff') + kernel
        uf2 = pack_uf2.pack(raw)
        info.update(verify.verify_boot_prefix(raw))
        info.update(verify.verify_uf2(uf2, raw))
        info.update(
            {
                'status': 'source-built native RP2040 Linux candidate; physical boot not established by this script',
                'board_profile': 'usb-busybox',
                'combined_raw_sha256': verify.sha(raw),
                'combined_raw_bytes': len(raw),
            }
        )
        for dest, data in (
            (rawout, raw),
            (out, uf2),
            (metaout, (json.dumps(info, indent=2) + '\n').encode()),
        ):
            # O_EXCL prevents replacing an earlier build, even in a race.
            with dest.open('xb') as f:
                f.write(data)
        print(
            'PASS native kernel, BusyBox XIP, boot2, FDT, memory bounds and exact UF2 reconstruction.'
        )
        print('UF2:', out.name, info['uf2_sha256'], info['uf2_bytes'], 'bytes')
        print('No hardware actions.')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, AssertionError, subprocess.CalledProcessError) as exc:
        print('REFUSED:', exc, file=sys.stderr)
        sys.exit(1)
