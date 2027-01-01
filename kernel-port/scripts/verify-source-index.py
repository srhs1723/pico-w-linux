#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Verify the three full source trees directly from the repository's Git blobs."""

import argparse, hashlib, json, os, stat, subprocess
from pathlib import Path


def content_hash(entries):
    h = hashlib.sha256()
    for name, kind, digest in sorted(entries):
        h.update((name + '\0' + kind + '\0' + digest + '\n').encode())
    return h.hexdigest()


def verify(root, ref, check_worktree):
    manifest = json.loads((root / 'source-trees.json').read_text())
    for treename, meta in manifest['trees'].items():
        raw = subprocess.check_output(
            ['git', '-C', str(root), 'ls-tree', '-r', '-z', ref, '--', treename]
        )
        records = []
        prefix = treename + '/'
        for line in raw.split(b'\0'):
            if not line:
                continue
            mode, typ, oidpath = line.split(b' ', 2)
            oid, path = oidpath.split(b'\t', 1)
            name = os.fsdecode(path)
            if (
                typ != b'blob'
                or not name.startswith(prefix)
                or mode not in (b'100644', b'100755', b'120000')
            ):
                raise ValueError('unexpected git entry ' + name)
            records.append((name[len(prefix) :], mode, oid))
        entries = []
        nfile = nlink = nexe = 0
        batch = subprocess.Popen(
            ['git', '-C', str(root), 'cat-file', '--batch'],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        try:
            for n, (name, mode, oid) in enumerate(records, 1):
                batch.stdin.write(oid + b'\n')
                batch.stdin.flush()
                header = batch.stdout.readline().split()
                if len(header) != 3 or header[:2] != [oid, b'blob']:
                    raise ValueError('missing blob ' + name)
                size = int(header[2])
                data = batch.stdout.read(size)
                if len(data) != size or batch.stdout.read(1) != b'\n':
                    raise ValueError('short blob ' + name)
                digest = hashlib.sha256(data).hexdigest()
                kind = 'symlink' if mode == b'120000' else 'file'
                nlink += kind == 'symlink'
                nfile += kind == 'file'
                nexe += mode == b'100755'
                if check_worktree:
                    p = root / treename / name
                    if kind == 'symlink':
                        if not p.is_symlink() or os.fsencode(os.readlink(p)) != data:
                            raise ValueError('worktree symlink differs ' + name)
                    else:
                        if not p.is_file() or p.is_symlink():
                            raise ValueError('worktree file missing ' + name)
                        with p.open('rb') as f:
                            actual = hashlib.file_digest(f, 'sha256').hexdigest()
                        if actual != digest or bool(p.stat().st_mode & 0o111) != (
                            mode == b'100755'
                        ):
                            raise ValueError('worktree bytes/mode differ ' + name)
                entries.append((name, kind, digest))
                if n % 10000 == 0:
                    print(treename + ': verified', n, 'Git blobs', flush=True)
        finally:
            batch.stdin.close()
            if batch.wait() != 0:
                raise ValueError('git cat-file failed')
        digest = content_hash(entries)
        if (digest, nfile, nlink) != (
            meta['tree_content_sha256'],
            meta['regular_files'],
            meta['symlinks'],
        ):
            raise ValueError(
                f'{treename}: expected {meta["tree_content_sha256"]}, got {digest}; {nfile} files, {nlink} symlinks'
            )
        print(
            'PASS',
            treename,
            digest,
            nfile,
            'regular files,',
            nlink,
            'symlinks,',
            nexe,
            'executable files',
            flush=True,
        )


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('--ref', default='HEAD')
    a.add_argument(
        '--worktree',
        action='store_true',
        help='also verify POSIX checkout contents and executable bits',
    )
    args = a.parse_args()
    root = Path(__file__).resolve().parents[2]
    verify(root, args.ref, args.worktree)


if __name__ == '__main__':
    main()
