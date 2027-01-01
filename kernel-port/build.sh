#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Build the actual Linux ARMv6-M XIP kernel only. This script never accesses hardware.
set -Eeuo pipefail
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
ROOT="$(dirname -- "$HERE")"
export LC_ALL=C TZ=UTC PYTHONDONTWRITEBYTECODE=1
BUILD="${BUILD_DIR:-$ROOT/build}"
mkdir -p -- "$BUILD"
BUILD="$(cd -- "$BUILD" && pwd -P)"
export BUILD_DIR="$BUILD"
SRC="${KERNEL_SRC:-$BUILD/linux-4.4.302-rp2040}"
if [[ ! -d "$SRC" ]]; then
  [[ -z "${KERNEL_SRC:-}" ]] || { echo 'KERNEL_SRC directory is missing.' >&2; exit 2; }
  bash "$HERE/prepare.sh"
fi
SRC="$(cd -- "$SRC" && pwd -P)"
O="$BUILD/kernel"
CROSS_COMPILE="${CROSS_COMPILE:-arm-none-eabi-}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN)}"
[[ "$JOBS" =~ ^[1-9][0-9]*$ ]]
for t in gcc ld as nm objcopy readelf; do command -v "${CROSS_COMPILE}$t" >/dev/null; done
command -v gcc make bc python3 sha256sum
if [[ "${REFERENCE_PAYLOADS:-0}" = 1 ]]; then
  BUSYBOX="${BUSYBOX_BFLT:-$ROOT/userspace/reference/busybox.bflt}"
  CPIO="${INITRAMFS_CPIO:-$ROOT/userspace/reference/initramfs.cpio}"
  printf '%s  %s\n' 7c65a31c0b4ccc37c971f2e637fda3843cc185c8a99ee6560c8c7fc0a3f7327e "$BUSYBOX" | sha256sum -c -
  printf '%s  %s\n' 0476efcd3612315e79229501c21dd79e91e55bdecf5fba29246360058fc557d7 "$CPIO" | sha256sum -c -
else
  BUSYBOX="${BUSYBOX_BFLT:-$BUILD/userspace/busybox.bflt}"
  CPIO="${INITRAMFS_CPIO:-$BUILD/userspace/initramfs.cpio}"
fi
if [[ ! -s "$BUSYBOX" || ! -s "$CPIO" ]]; then
  echo 'Missing payloads. Run userspace/build.sh or choose the verified reference payloads.' >&2; exit 2
fi
BUSYBOX="$(realpath -- "$BUSYBOX")"; CPIO="$(realpath -- "$CPIO")"
for path in "$SRC" "$O" "$BUSYBOX" "$CPIO"; do case "$path" in *[[:space:]]*|*'"'*) echo 'Avoid whitespace and quotes in source/build paths.' >&2; exit 2;; esac; done
[[ -f "$SRC/fs/rp2040-xipfs.c" && -f "$SRC/arch/arm/mach-rp2040/board-dt.c" ]] || { echo 'KERNEL_SRC is not the RP2040 port.' >&2; exit 2; }
python3 -B - "$BUSYBOX" "$CPIO" <<'PY'
import pathlib,struct,sys
b=pathlib.Path(sys.argv[1]).read_bytes()
assert len(b)>=64 and b[:4]==b'bFLT'
rev,entry,start,end,bss,stack,reloc,n,flags,date=struct.unpack_from('>10I',b,4)
assert rev==4 and entry&1 and 64<=entry<start<=end<=bss and stack>0 and flags==2
assert end==reloc and reloc+4*n==len(b)
assert pathlib.Path(sys.argv[2]).read_bytes().startswith(b'070701')
PY
mkdir -p "$O"
# Do not share the source checkout's Kbuild output: separate O= directory.
cp -- "$HERE/config/pico-w-v6-lowram.config" "$O/.config"
"$SRC/scripts/config" --file "$O/.config" --set-str INITRAMFS_SOURCE "$CPIO" --set-str RP2040_XIPFS_PAYLOAD "$BUSYBOX"
# Stable, public-safe build metadata. The physical test build had local compile
# metadata; this deliberately uses generic identities and has a distinct SHA.
export KBUILD_BUILD_USER=pico-linux-builder KBUILD_BUILD_HOST=reproducible
export KBUILD_BUILD_VERSION=14 KBUILD_BUILD_TIMESTAMP='Thu Dec 31 13:38:02 UTC 2026'
export SOURCE_DATE_EPOCH=1798724282
build=(make -C "$SRC" O="$O" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" HOSTCFLAGS="-Wall -O2 -fcommon")
"${build[@]}" olddefconfig
"${build[@]}" -j"$JOBS" xipImage
test -s "$O/vmlinux" && test -s "$O/arch/arm/boot/xipImage"
"${CROSS_COMPILE}readelf" -A "$O/vmlinux" | grep -E 'Tag_CPU_arch: v6(S)?-M'
"${CROSS_COMPILE}readelf" -A "$O/vmlinux" | grep 'Tag_THUMB_ISA_use: Thumb-1'
(cd "$O"; sha256sum vmlinux arch/arm/boot/xipImage > KERNEL-SHA256SUMS)
echo "Kernel built: $O/arch/arm/boot/xipImage"
echo 'A separately verified board prefix and UF2 packaging step are needed; nothing was flashed.'
