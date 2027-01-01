# Full corresponding source trees

The exact sources are directly browsable in Git, not just compressed
archives or individual port patches:

| Directory | Contents | Regular files | Original symlinks |
|---|---|---:|---:|
| [linux/](linux/) | Complete patched Linux 4.4.302 ARMv6-M RP2040 kernel | 52,290 | 21 |
| [userspace/busybox/](userspace/busybox/) | Complete patched BusyBox 1.36.1 | 2,788 | 0 |
| [userspace/uclibc-ng/](userspace/uclibc-ng/) | Complete pinned/patched uClibc-ng source | 4,916 | 0 |

All original upstream license and copyright notices are retained. The
kernel source is GPLv2; BusyBox is GPLv2; uClibc-ng includes LGPL and
other per-file licenses (see each original source/license file). The
complete pinned upstream archives and exact patch histories remain
available in [kernel-port/](kernel-port/) and
[userspace/upstream/](userspace/upstream/) for independent reconstruction.
The actual Pico W build configurations, conversion tools, board startup,
recovery init and source verification scripts also remain in the repo.

**No generated build outputs, private development-machine logs, caches,
or account metadata have been imported into these source trees.** Every
file in the kernel tree matches the prior clean archive reconstruction's
content fingerprint. Fresh BusyBox/uClibc source reconstruction was
checked byte-for-byte against the source used for the actual public
firmware build.

The machine-readable [source-trees.json](source-trees.json) records
all three tree fingerprints and exact archive/patch identities. To
independently check the actual committed Git blobs (including original
symlink targets), run:

```sh
python3 kernel-port/scripts/verify-source-index.py
# Also verify checkout contents and executable bits, on a POSIX filesystem:
python3 kernel-port/scripts/verify-source-index.py --worktree
```

For the fully tested, reproducible build path, use the pinned archive
scripts described in [kernel-port/README.md](kernel-port/README.md) and
[userspace/README.md](userspace/README.md). The browsable kernel tree
is already the exact patched source, so it can also be selected
directly with `KERNEL_SRC="$PWD/linux"`; the build output must be a
separate directory. Use a case-sensitive POSIX filesystem for the
full source checkout.
