# Upstream Linux source

This directory includes the complete, unmodified upstream Linux 4.4.302
release archive. Its SHA-256 is pinned in `SHA256SUMS`, the source-delta
manifest, and the preparation script.

- Official source: <https://cdn.kernel.org/pub/linux/kernel/v4.x/linux-4.4.302.tar.xz>
- SHA-256: `35017bb40b604e0b577fc2b87e727632b46608a2ba3a4f5858b9177f58f376b3`
- Archive size: 90,889,740 bytes.
- Original upstream detached tar signature and signed kernel-series SHA-256
  manifest are included for independent verification. We verified the archive
  SHA-256 against the official published manifest; we do **not** claim to
  have independently verified the PGP signature.
- `SYMLINKS.json` and `SYMLINKS.tar-exclude` list the exact 21 symlinks
  in the pinned archive. The build preparation script extracts regular
  entries first, then restores these original relative symlinks. This
  avoids a symlink creation ordering issue in some userspace filesystems.

The archive is redistributed under its original GPLv2 and other
per-file licenses. See the included original `COPYING` and all notices
inside the archive. The four port patches in the adjacent `patches/`
directory transform this exact archive into the source of the native
Pico W Linux kernel. The original upstream archive plus that exact
patch series, configuration and build scripts constitute the corresponding
kernel source.
