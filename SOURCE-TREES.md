# Corresponding source trees

The complete patched V7 source is directly browsable in Git. Pinned upstream archives and cumulative patches are retained for independent reconstruction.

| Directory | Source | Regular files | Symlinks |
| :--- | :--- | ---: | ---: |
| [linux/](linux/) | Linux 4.4.302 ARMv6-M RP2040 port | 52,290 | 21 |
| [userspace/busybox/](userspace/busybox/) | BusyBox 1.36.1, patched | 2,788 | 0 |
| [userspace/uclibc-ng/](userspace/uclibc-ng/) | Pinned, patched uClibc-ng | 4,916 | 0 |

## Content fingerprints

Current V7 tree-content SHA-256 values (defined in [source-trees.json](source-trees.json)):

```text
linux                   9872f4b99819871a6bc8ce6be7e92284fffb26d046c2b50daa0fa89ada8b8054
userspace/busybox       ea892b7a6e086e30cd19492936eb8710a3e84325071d253ce1660c0b0a47086f
userspace/uclibc-ng     5ec62826f82667d117d64f357d1600819ef5b0c77d55fe1a4215bd27a84a5630
```

V7 adds a cumulative fifth kernel patch; the BusyBox/uClibc-ng source trees are unchanged, with the applet configuration updated separately. The historical four-patch V6 kernel tree has SHA-256 `26c458938c855a7c6a760feb0899f292d6693787ae51cd33a808e7f343b58e72` at [v1.0 source](https://github.com/srhs1723/pico-w-linux/tree/v1.0). Exact archive and patch hashes for all current trees are in the machine-readable index.

## Verify and rebuild

The source trees exclude generated build outputs, private logs, caches and account metadata. The V6 source matched the clean archive reconstruction; V7 was staged from verified V6 source plus the exact linked kernel changes. Fresh BusyBox/uClibc-ng source reconstruction was checked byte-for-byte against the public firmware build.

Verify the actual committed Git blobs and original symlink targets:

```sh
python3 kernel-port/scripts/verify-source-index.py
# Also verify checkout contents and executable bits, on a POSIX filesystem:
python3 kernel-port/scripts/verify-source-index.py --worktree
```

Use the pinned archive scripts in [kernel-port/README.md](kernel-port/README.md) and [userspace/README.md](userspace/README.md) to rebuild. The exact browsable kernel tree can also be selected using `KERNEL_SRC="$PWD/linux"`; use a separate output directory on a case-sensitive POSIX filesystem.

Kernel source is GPLv2; BusyBox is GPLv2; uClibc-ng includes LGPL and other per-file licenses. Original notices and corresponding source are retained in [kernel-port/](kernel-port/) and [userspace/upstream/](userspace/upstream/), including the pinned archives and exact patch history. Build configs, conversion tools, board startup, recovery init and verification scripts remain in the repository.
