#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Create native ARM bFLT + compact deterministic newc initramfs, no root needed."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('payload', type=Path)
p.add_argument('other_payload', type=Path)
p.add_argument('out', type=Path)
a = p.parse_args()
payload = a.payload.read_bytes()
if payload != a.other_payload.read_bytes():
    raise SystemExit('recovery executable differs across link origins')
if not 0 < len(payload) < 4096:
    raise SystemExit('invalid recovery payload size')
stack = 896
textend = (64 + len(payload) + 31) & ~31
flat = struct.pack('>4s15I', b'bFLT', 4, 65, textend, textend, textend,
                   stack, textend, 0, 1, 0, *([0] * 5))
flat += payload + bytes(textend - 64 - len(payload))
# Linux 4.4 NOMMU flat loader: argv/env and aligned data begin in same mapping.
# Enforce one-page normal init (short boot argv and standard HOME/TERM).
arglen = sum(len(s) + 1 for s in ('/init', 'HOME=/', 'TERM=linux'))
extra = (arglen + 8 * 4 + 7) & ~7
if textend + stack + extra + 32 > 4096:
    raise SystemExit('recovery executable too large for safe normal 4KiB mapping')
entries = [
    ('.', 0o040755, b'', 1, 2, 0, 0),
    ('bin', 0o040755, b'', 2, 2, 0, 0),
    ('dev', 0o040755, b'', 3, 2, 0, 0),
    ('proc', 0o040555, b'', 4, 2, 0, 0),
    ('tmp', 0o041777, b'', 5, 2, 0, 0),
    ('sbin', 0o040755, b'', 6, 2, 0, 0),
    ('dev/console', 0o020600, b'', 7, 1, 5, 1),
    ('dev/null', 0o020666, b'', 8, 1, 1, 3),
    # One real inode; only final hardlink stores the data.
    ('init', 0o100755, b'', 100, 3, 0, 0),
    ('sbin/init', 0o100755, b'', 100, 3, 0, 0),
    ('bin/sh', 0o100755, flat, 100, 3, 0, 0),
]
def add(buf, name, mode, data, ino, nlink, rmajor, rminor):
    path = name.encode() + b'\0'
    fields = (ino, mode, 0, 0, nlink, 0, len(data), 0, 0,
              rmajor, rminor, len(path), 0)
    buf.extend(b'070701' + b''.join(f'{v:08X}'.encode() for v in fields) + path)
    buf.extend(bytes(-len(buf) % 4))
    buf.extend(data)
    buf.extend(bytes(-len(buf) % 4))
b = bytearray()
for x in entries:
    add(b, *x)
add(b, 'TRAILER!!!', 0, b'', 0, 1, 0, 0)
b.extend(bytes(-len(b) % 512))

# Independently parse inode-keyed hardlinks and all bytes.
off, seen, inode_content, alias = 0, {}, {}, {}
while off + 110 <= len(b):
    assert b[off:off+6] == b'070701'
    fields = [int(b[i:i+8], 16) for i in range(off+6, off+110, 8)]
    ino, mode, uid, gid, nlink, mtime, size, maj, min_, rm, rn, ns, ck = fields
    raw = b[off+110:off+110+ns]
    assert 2 <= ns <= 256 and raw[-1:] == b'\0' and b'\0' not in raw[:-1]
    name = bytes(raw[:-1]).decode()
    off = (off + 110 + ns + 3) & ~3
    data = bytes(b[off:off+size])
    assert len(data) == size
    off = (off + size + 3) & ~3
    if name == 'TRAILER!!!':
        break
    assert name not in seen and uid == gid == mtime == ck == 0
    seen[name] = (ino, mode, nlink, rm, rn, data)
    if mode & 0o170000 == 0o100000:
        key = (ino, maj, min_)
        alias[name] = key
        if size:
            assert key not in inode_content
            inode_content[key] = data
else:
    raise AssertionError('missing CPIO trailer')
assert not any(b[off:])
assert len(seen) == len(entries)
assert {alias[n] for n in ('init', 'bin/sh', 'sbin/init')} == {(100, 0, 0)}
assert inode_content == {(100, 0, 0): flat}
assert all(seen[n][2] == 3 and seen[n][1] == 0o100755 for n in alias)
assert seen['dev/console'][3:5] == (5, 1) and seen['dev/null'][3:5] == (1, 3)
a.out.mkdir(parents=True, exist_ok=True)
(a.out/'init.bflt').write_bytes(flat)
(a.out/'initramfs.cpio').write_bytes(b)
report = {
    'abi': 'ARM ELF EABI Thumb-1 Linux NOMMU bFLT revision 4',
    'payload_bytes': len(payload), 'bflt_bytes': len(flat), 'stack_bytes': stack,
    'normal_init_mapping_model_bytes': 4096,
    'initramfs_bytes': len(b), 'regular_file_data_inodes': 1,
    'initramfs_sha256': hashlib.sha256(b).hexdigest(),
    'bflt_sha256': hashlib.sha256(flat).hexdigest(),
    'aliases': ['/init', '/sbin/init', '/bin/sh'],
}
(a.out/'recovery-manifest.json').write_text(json.dumps(report, indent=2)+'\n')
print(json.dumps(report, indent=2))
