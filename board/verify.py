#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Independent native ARMv6-M ELF, XIP bFLT and RP2040 UF2 verification."""

import argparse, bisect, hashlib, json, os, re, struct, subprocess, sys, tempfile
from pathlib import Path

TOOLS = os.environ.get("CROSS_COMPILE", "arm-none-eabi-")
FLASH0, FLASH_LIMIT = 0x10000000, 0x10200000
KERNEL0 = 0x10001000
RAM0, RAM_LIMIT = 0x20000000, 0x20040000  # main SRAM only; scratch reserved


def req(ok, msg):
    if not ok:
        raise ValueError(msg)


def sha(x):
    return hashlib.sha256(x).hexdigest()


def run(tool, *args):
    return subprocess.run(
        [str(TOOLS) + tool, *map(str, args)], check=True, capture_output=True, text=True
    ).stdout


def within(a, n, lo, hi):
    return n >= 0 and lo <= a <= a + n <= hi


def elf_meta(path):
    b = path.read_bytes()
    req(b[:6] == b'\x7fELF\x01\x01', str(path) + ': not ELF32 LE')
    h = struct.unpack_from('<16sHHIIIIIHHHHHH', b)
    req(h[1:3] == (2, 40), 'not linked executable ARM ELF')
    entry, phoff, phent, phnum = h[4], h[5], h[9], h[10]
    req(phent == 32 and phoff + phent * phnum <= len(b), 'invalid PHDRs')
    loads = []
    for i in range(phnum):
        t, off, v, p, fs, ms, flags, align = struct.unpack_from('<8I', b, phoff + 32 * i)
        if t != 1:
            continue
        req(fs <= ms and off + fs <= len(b), 'invalid LOAD')
        req(
            within(v, ms, FLASH0, FLASH_LIMIT) or within(v, ms, RAM0, RAM_LIMIT),
            f'LOAD outside stock main SRAM/flash: {v:#x}+{ms:#x}',
        )
        req(not fs or within(p, fs, FLASH0, FLASH_LIMIT), f'non-XIP LOAD backing: {p:#x}+{fs:#x}')
        if fs or ms:
            loads.append((v, p, fs, ms, flags))
    req(loads, 'no LOADs')
    return b, entry, loads


def thumb_audit(path):
    attrs = run('readelf', '-A', path)
    req(re.search(r'Tag_CPU_arch:\s+v6(?:S)?-M\b', attrs), 'linked ELF is not native ARMv6-M')
    req(
        'Tag_CPU_arch_profile: Microcontroller' in attrs and 'Tag_THUMB_ISA_use: Thumb-1' in attrs,
        'linked ELF does not declare Thumb-1 M-profile',
    )
    req('Tag_FP_arch:' not in attrs, 'FPU instructions/attributes not permitted on RP2040')
    syms = run('readelf', '-sW', path)
    req(
        not re.search(r'\s\$a(?:\.\d+)?\s*$', syms, re.M),
        'linked ELF contains ARM-state mapping symbols',
    )
    dis = run('objdump', '-d', path)
    total = wide = 0
    forbidden = []
    # ARMv6-M supports only a subset of the 32-bit Thumb system and branch
    # encodings. Respect objdump mapping symbols for literal pools/data.
    allowed_wide = {'bl', 'dmb', 'dsb', 'isb', 'mrs', 'msr'}
    # GNU objdump displays embedded string/literal data as wide hex
    # dumps, not instructions. Use ARM ELF mapping symbols AND the
    # assembler's tab-separated instruction form, never ASCII dump text.
    mappings = []
    for line in syms.splitlines():
        m = re.match(
            r'^\s*\d+:\s+([0-9a-fA-F]+)\s+\d+\s+NOTYPE\s+LOCAL\s+DEFAULT\s+\d+\s+\$([td])(?:\.\d+)?\s*$',
            line,
        )
        if m:
            mappings.append((int(m[1], 16), m[2]))
    mappings.sort()
    positions = [x[0] for x in mappings]
    for line in dis.splitlines():
        m = re.match(r'^\s*([0-9a-fA-F]+):\t([0-9a-fA-F ]+)\t(\S+)', line)
        if not m:
            continue
        addr, raw, op = m.groups()
        i = bisect.bisect_right(positions, int(addr, 16)) - 1
        if i >= 0 and mappings[i][1] == 'd':
            continue
        fields = raw.split()
        if len(fields) not in (1, 2):
            continue
        a = fields[0]
        b = fields[1] if len(fields) == 2 else None
        if op.startswith('.') or op == '(bad)':
            if op == '(bad)':
                forbidden.append(line)
            continue
        total += 1
        if len(a) == 8:
            forbidden.append(line)
        elif b:
            wide += 1
            if op.lower() not in allowed_wide:
                forbidden.append(line)
            elif op.lower() in ('mrs', 'msr') and re.search(
                r'\b(?:basepri(?:_max)?|faultmask|cpsr|spsr)\b', line, re.I
            ):
                forbidden.append(line)
        elif (
            op.lower() in ('it', 'itt', 'ite', 'ittt', 'ittee', 'cps', 'setend')
            or 'UNDEFINED' in line
        ):
            forbidden.append(line)
    req(total > 1000, 'not enough decoded real kernel instructions')
    req(not forbidden, 'unsupported/unknown instructions found: ' + repr(forbidden[:12]))
    return {'attributes': attrs, 'decoded_instructions': total, 'allowed_wide_instructions': wide}


def names_from_nm(text):
    d = {}
    for l in text.splitlines():
        m = re.match(r'^([0-9a-fA-F]+)\s+\S\s+(.+)$', l)
        if m:
            d[m.group(2)] = int(m.group(1), 16)
    return d


def verify_kernel(elf, xip, busybox, scratch):
    """Verify real linked native kernel and embedded executable against sources."""
    v, entry, loads = elf_meta(elf)
    raw = xip.read_bytes()
    req(entry == KERNEL0 + 1, 'kernel ELF is not the expected Thumb XIP entry')
    spans = [(p, p + fs) for va, p, fs, ms, flags in loads if fs]
    req(min(a for a, z in spans) == KERNEL0, 'kernel LOAD origin mismatch')
    req(max(z for a, z in spans) <= FLASH_LIMIT, 'kernel exceeds stock 2MiB flash')
    req(0 < len(raw) == max(z for a, z in spans) - KERNEL0, 'XIP/LOAD span mismatch')
    ram = [(va, va + ms) for va, p, fs, ms, flags in loads if ms and RAM0 <= va < RAM_LIMIT]
    req(ram, 'kernel has no main SRAM data')
    high = max(z for a, z in ram)
    req(RAM_LIMIT - high >= 64 * 1024, 'insufficient static SRAM headroom')
    names = names_from_nm(run('nm', '-n', elf))
    for name in (
        'stext',
        'start_kernel',
        'rest_init',
        'kernel_init',
        'sys_read',
        'sys_write',
        'rp_timer_init',
        'pico_console_init',
        'pico_usb_init',
        'pico_adc_read',
        '__initramfs_start',
        '__initramfs_size',
        'rp2040_early_uart_setup',
        'rp2040_xip_blob_start',
        'rp2040_xip_blob_end',
        'rp2040_xip_blob_limit',
    ):
        req(name in names, 'missing actual kernel symbol ' + name)
    req('sys_newuname' in names or 'sys_uname' in names, 'real uname syscall missing')
    req('pl011_init' not in names, 'full PL011 driver not in low-RAM USB profile')
    payload = busybox.read_bytes()
    req(payload[:4] == b'bFLT' and len(payload) >= 64, 'invalid BusyBox bFLT header')
    rev, ent, ds, de, be, stack, rs, rc, flags, date = struct.unpack_from('>10I', payload, 4)
    req(
        rev == 4
        and ent & 1
        and 64 <= ent < ds <= de <= be
        and de == rs
        and rs + 4 * rc == len(payload),
        'invalid native bFLT bounds/relocations',
    )
    req(flags == 2 and stack > 0, 'expected uncompressed GOTPIC flash XIP BusyBox')
    a, z, l = (
        names[n] for n in ('rp2040_xip_blob_start', 'rp2040_xip_blob_end', 'rp2040_xip_blob_limit')
    )
    req(
        KERNEL0 <= a < z <= l <= KERNEL0 + len(raw)
        and a % 4096 == 0
        and l % 4096 == 0
        and z - a == len(payload),
        'invalid XIP payload linker symbols',
    )
    req(raw[a - KERNEL0 : z - KERNEL0] == payload, 'embedded bytes differ from BusyBox input')
    req(not any(raw[z - KERNEL0 : l - KERNEL0]), 'nonzero XIP padding')
    audit = thumb_audit(elf)
    dst = scratch / 'reproduced-xip.bin'
    run('objcopy', '-O', 'binary', '-R', '.comment', '-S', elf, dst)
    req(dst.read_bytes() == raw, 'XIP image is not exact objcopy of linked kernel')
    return {
        'kernel_elf_sha256': sha(v),
        'kernel_xip_sha256': sha(raw),
        'kernel_xip_bytes': len(raw),
        'kernel_entry': hex(entry),
        'main_sram_highwater': hex(high),
        'main_sram_above_static_bytes': RAM_LIMIT - high,
        'reserved_scratch_bytes': 8192,
        'elf_loads': [
            dict(vaddr=hex(va), paddr=hex(p), filesz=fs, memsz=ms, flags=f)
            for va, p, fs, ms, f in loads
        ],
        'instruction_audit': audit,
        'xip_payload': {
            'name': 'busybox',
            'sha256': sha(payload),
            'bytes': len(payload),
            'flash_address': hex(a),
            'bflt_flags': flags,
            'bflt_stack_bytes': stack,
        },
    }


def verify_boot_prefix(raw):
    import binascii

    req(4096 < len(raw) <= FLASH_LIMIT - FLASH0, 'combined image length outside stock flash')

    def rev(x, n):
        return int(f'{x:0{n}b}'[::-1], 2)

    crc = rev(binascii.crc32(bytes(rev(b, 8) for b in raw[:252]), 0) ^ 0xFFFFFFFF, 32)
    req(crc == struct.unpack_from('<I', raw, 252)[0], 'invalid boot2 CRC')
    sp, pc = struct.unpack_from('<II', raw, 256)
    req(
        sp == RAM_LIMIT + 8192 and sp % 8 == 0 and pc & 1 and FLASH0 + 256 <= pc & ~1 < KERNEL0,
        'invalid boot ROM vector',
    )
    prefix = raw[:4096]
    candidates = []
    for i in range(256, 4096 - 40, 8):
        if prefix[i : i + 4] == b'\xd0\x0d\xfe\xed':
            n = struct.unpack_from('>I', prefix, i + 4)[0]
            if 40 <= n <= 4096 - i:
                dt = prefix[i : i + n]
                if b'rp2040_early_uart=1 console=ttyPICO0 rdinit=/bin/sh\0' in dt:
                    candidates.append((i, dt))
    req(len(candidates) == 1, 'missing/ambiguous correct BusyBox PID1 device tree')
    i, dt = candidates[0]
    req(
        b'raspberrypi,pico-w-rp2040\0' in dt
        and b'arm,pl011' not in dt
        and b'fixed-clock' not in dt,
        'wrong RP2040 USB-only FDT',
    )
    req(
        not any(b != 255 for b in prefix[i + len(dt) :]), 'unexpected data after FDT in boot prefix'
    )
    return {
        'boot2_sha256': sha(raw[:256]),
        'boot2_crc': f'{crc:08x}',
        'dtb_sha256': sha(dt),
        'dtb_bytes': len(dt),
        'dtb_offset': hex(i),
        'board_prefix_sha256': sha(prefix[: i + len(dt)]),
    }


def verify_uf2(uf2, raw):
    req(uf2 and len(uf2) % 512 == 0, 'invalid UF2 length')
    n = len(uf2) // 512
    entries = {}
    for off in range(0, len(uf2), 512):
        block = uf2[off : off + 512]
        m0, m1, flags, target, size, index, total, family = struct.unpack_from('<8I', block)
        req(
            (m0, m1, flags, size, total, family)
            == (0x0A324655, 0x9E5D5157, 0x2000, 256, n, 0xE48BFF56),
            'invalid RP2040 UF2 record/header',
        )
        req(
            index < n
            and index not in entries
            and target == FLASH0 + index * 256
            and target + 256 <= FLASH_LIMIT,
            'invalid UF2 block index or address',
        )
        req(struct.unpack_from('<I', block, 508)[0] == 0x0AB16F30, 'invalid UF2 end magic')
        entries[index] = block[32:288]
    restored = b''.join(entries[i] for i in range(n))
    req(
        restored[: len(raw)] == raw
        and not any(restored[len(raw) :])
        and len(restored) - len(raw) < 256,
        'UF2 differs from raw image or invalid final padding',
    )
    return {
        'uf2_sha256': sha(uf2),
        'uf2_bytes': len(uf2),
        'uf2_records': n,
        'flash_payload_bytes': len(restored),
    }


def add_args(p):
    p.add_argument('--kernel-elf', type=Path, required=True)
    p.add_argument('--kernel-xip', type=Path, required=True)
    p.add_argument('--busybox-bflt', type=Path, required=True)
    p.add_argument('--cross-compile', default=TOOLS, help='ARM GNU toolchain prefix')


def main():
    global TOOLS
    p = argparse.ArgumentParser(description=__doc__)
    add_args(p)
    p.add_argument('--raw', type=Path, required=True)
    p.add_argument('--uf2', type=Path, required=True)
    args = p.parse_args()
    TOOLS = args.cross_compile
    with tempfile.TemporaryDirectory(prefix='pico-verify-', dir=args.raw.parent) as td:
        info = verify_kernel(args.kernel_elf, args.kernel_xip, args.busybox_bflt, Path(td))
        raw = args.raw.read_bytes()
        req(raw[4096:] == args.kernel_xip.read_bytes(), 'combined raw XIP differs from kernel')
        info.update(verify_boot_prefix(raw))
        info.update(verify_uf2(args.uf2.read_bytes(), raw))
        print(json.dumps(info, indent=2))
        print(
            'PASS native ARMv6-M kernel, exact XIP BusyBox, boot prefix, flash/SRAM bounds and UF2 bytes.'
        )


if __name__ == '__main__':
    try:
        main()
    except (
        OSError,
        ValueError,
        AssertionError,
        struct.error,
        subprocess.CalledProcessError,
    ) as exc:
        print('REFUSED:', exc, file=sys.stderr)
        sys.exit(1)
