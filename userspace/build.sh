#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Build userspace from corresponding source. No sudo, host install or flashing.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
ROOT="$(cd "$HERE/.." && pwd -P)"
usage() {
  echo 'Usage: userspace/build.sh [all|busybox|recovery]' >&2
}
[[ $# -le 1 ]] || { usage; exit 2; }
MODE="${1:-all}"
case "$MODE" in all|busybox|recovery) ;; *)
  usage; exit 2;;
esac
BUILD_DIR="${BUILD_DIR:-$ROOT/build/userspace}"
KERNEL_SRC="${KERNEL_SRC:-$ROOT/build/linux-4.4.302-rp2040}"
CROSS_COMPILE="${CROSS_COMPILE:-arm-none-eabi-}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}"
[[ "$JOBS" =~ ^[1-9][0-9]*$ ]] || { echo 'JOBS must be a positive integer.' >&2; exit 2; }
# Check the canonical destination before creating any directory or build file.
# Keeping in-repository outputs under build/ also keeps vendor and reference
# source trees (including upstream/SHA256SUMS) out of harm's way.
BUILD_DIR="$(realpath -m -- "$BUILD_DIR")"
case "$BUILD_DIR" in
  "$ROOT/build"|"$ROOT/build/"*) ;;
  "$ROOT"|"$ROOT/"*)
    echo 'Use a separate build directory under build/ or outside the repository.' >&2; exit 2;;
esac
if [[ "$MODE" != recovery ]]; then
  KERNEL_SRC="$(realpath -m -- "$KERNEL_SRC")"
  [[ -f "$KERNEL_SRC/Makefile" ]] || {
    echo 'Prepare the pinned Linux source first (kernel-port/prepare.sh), or set KERNEL_SRC.' >&2; exit 2; }
  case "$BUILD_DIR" in "$KERNEL_SRC"|"$KERNEL_SRC/"*)
    echo 'Build output must not be inside the Linux source tree.' >&2; exit 2;;
  esac
  if [[ -e "$BUILD_DIR/sources/uclibc-ng-xtensa-28290f2b8d06cc44ddb615bcb2a8657ae8880367" ||
        -e "$BUILD_DIR/sources/busybox-1.36.1" ]]; then
    echo 'Build source directories already exist. Set BUILD_DIR to a new empty build path.' >&2; exit 2
  fi
fi
BUSYBOX_PROFILE="${BUSYBOX_PROFILE:-v7-compact}"
case "$BUSYBOX_PROFILE" in
  v7-compact) BB_CONFIG="$HERE/configs/busybox.config" ;;
  v6-lowram) BB_CONFIG="$HERE/configs/busybox-v6-lowram.config" ;;
  *) echo 'BUSYBOX_PROFILE must be v7-compact or v6-lowram.' >&2; exit 2 ;;
esac
mkdir -p "$BUILD_DIR"
G="$(command -v "${CROSS_COMPILE}gcc")" || {
  echo 'ARM Thumb-1 GCC toolchain not found; set CROSS_COMPILE.' >&2; exit 2; }
G="$(cd "$(dirname "$G")" && pwd -P)/$(basename "$G")"
CROSS_COMPILE="${G%gcc}"
for t in gcc ld objcopy readelf ar nm strip; do
  command -v "${CROSS_COMPILE}$t" >/dev/null
done
for t in sha256sum python3 make patch tar; do command -v "$t" >/dev/null; done
# Old kconfig/Makefiles do not safely support spaces in source/build paths.
case "$HERE$BUILD_DIR$CROSS_COMPILE$KERNEL_SRC" in *" "*)
  echo 'Use repository/build/toolchain paths without spaces.' >&2; exit 2;;
esac
mkdir -p "$BUILD_DIR"/{.home,.tmp}
export HOME="$BUILD_DIR/.home" TMPDIR="$BUILD_DIR/.tmp"
export XDG_CACHE_HOME="$HOME/cache" XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export PYTHONDONTWRITEBYTECODE=1 LC_ALL=C TZ=UTC
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1798724220}"
export CROSS_COMPILE
echo "Using $("$G" -dumpfullversion) ($("$G" -dumpmachine))"

build_recovery() {
  local out="$BUILD_DIR/recovery"
  mkdir -p "$out"
  local cflags=(-mcpu=cortex-m0plus -mthumb -Os -ffreestanding -fpie
    -fno-builtin -fno-common -fno-unwind-tables -fno-asynchronous-unwind-tables
    -fno-stack-protector -fno-jump-tables -fdata-sections -ffunction-sections
    -fstack-usage -Wall -Wextra -Werror)
  "$G" "${cflags[@]}" -c "$HERE/recovery/start.S" -o "$out/start.o"
  "$G" "${cflags[@]}" -c "$HERE/recovery/init.c" -o "$out/init.o"
  "${CROSS_COMPILE}readelf" -r "$out/init.o" > "$out/init.relocations"
  if grep -E 'R_ARM_.*ABS|R_ARM_.*GOT|\.rel\.data' "$out/init.relocations"; then
    echo 'Recovery uses forbidden absolute/data relocations' >&2; exit 1
  fi
  "${CROSS_COMPILE}ld" --defsym=ORIGIN_ADDR=0x10000 -T "$HERE/recovery/link.ld" \
    --gc-sections -o "$out/init.elf" "$out/start.o" "$out/init.o"
  "${CROSS_COMPILE}objcopy" -O binary -j .payload "$out/init.elf" "$out/init.payload"
  "${CROSS_COMPILE}ld" --defsym=ORIGIN_ADDR=0x20000 -T "$HERE/recovery/link.ld" \
    --gc-sections -o "$out/init-other.elf" "$out/start.o" "$out/init.o"
  "${CROSS_COMPILE}objcopy" -O binary -j .payload "$out/init-other.elf" "$out/init-other.payload"
  cmp "$out/init.payload" "$out/init-other.payload"
  python3 -B "$HERE/tools/pack-recovery.py" "$out/init.payload" "$out/init-other.payload" "$BUILD_DIR"
}
build_busybox() {
  local sources="$BUILD_DIR/sources" headers="$BUILD_DIR/linux-headers"
  local U="$sources/uclibc-ng-xtensa-28290f2b8d06cc44ddb615bcb2a8657ae8880367"
  local D="$sources/busybox-1.36.1"
  local sysroot="$BUILD_DIR/sysroot"
  # A genuinely clean source build; never destroy an existing tree.
  if [[ -e "$U" || -e "$D" ]]; then
    echo 'Build source directories already exist. Set BUILD_DIR to a new empty build path.' >&2; exit 2
  fi
  mkdir -p "$sources" "$headers" "$sysroot"
  (cd "$HERE/upstream" && sha256sum -c SHA256SUMS)
  tar -xjf "$HERE/upstream/busybox-1.36.1.tar.bz2" -C "$sources"
  tar -xzf "$HERE/upstream/uclibc-ng-xtensa-28290.tar.gz" -C "$sources"
  for p in uclibc-thumb1-split-pic.patch uclibc-dir512.patch; do
    patch --batch --forward -d "$U" -p1 < "$HERE/patches/$p"
  done
  for p in busybox-integer-printf.patch busybox-pid1-smallram.patch \
           busybox-literal-bracket.patch busybox-sharedbuf256.patch; do
    patch --batch --forward -d "$D" -p1 < "$HERE/patches/$p"
  done
  make -C "$KERNEL_SRC" O="$headers" ARCH=arm INSTALL_HDR_PATH="$sysroot/usr" headers_install
  cp "$HERE/configs/uclibc.config" "$U/.config"
  cp "$BB_CONFIG" "$D/.config"
  # Inject build-local paths only, leaving exported configuration portable.
  python3 - "$U/.config" "$D/.config" "$sysroot/usr/include" "$CROSS_COMPILE" <<'PY'
from pathlib import Path
import re, sys
u, b = (Path(x) for x in sys.argv[1:3])
def replace(p, pairs):
    s = p.read_text()
    for key, value in pairs.items():
        assert '"' not in value and '\n' not in value
        s, count = re.subn(r'(?m)^'+re.escape(key)+r'="[^"]*"$',
                           lambda m: f'{key}="{value}"', s)
        assert count == 1, key
    p.write_text(s)
replace(u, {'KERNEL_HEADERS':sys.argv[3], 'CROSS_COMPILER_PREFIX':sys.argv[4]})
replace(b, {'CONFIG_CROSS_COMPILER_PREFIX':sys.argv[4]})
PY
  make -C "$U" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" oldconfig </dev/null
  make -C "$U" -j"$JOBS" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" all
  make -C "$U" -j"$JOBS" ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" \
    PREFIX="$sysroot" RUNTIME_PREFIX=/ DEVEL_PREFIX=/usr/ install_dev
  export PICO_CC="$G" PICO_SYSROOT="$sysroot" PICO_UCLIBC="$U"
  export PICO_XIP_LINKER="$HERE/tools/flat-xip.ld"
  make -C "$D" oldconfig </dev/null
  make -C "$D" -j"$JOBS" CC="$HERE/tools/arm-linux-pico-gcc.sh" \
    CROSS_COMPILE="$CROSS_COMPILE" ARCH=arm
  cp "$D/busybox_unstripped" "$BUILD_DIR/busybox.elf"
  "${CROSS_COMPILE}readelf" -h -A "$BUILD_DIR/busybox.elf" > "$BUILD_DIR/busybox.readelf"
  "${CROSS_COMPILE}nm" -u "$BUILD_DIR/busybox.elf" > "$BUILD_DIR/busybox.undefined"
  test ! -s "$BUILD_DIR/busybox.undefined"
  grep -q 'Tag_THUMB_ISA_use: Thumb-1' "$BUILD_DIR/busybox.readelf"
  "${CROSS_COMPILE}nm" -S "$BUILD_DIR/busybox.elf" |
    awk '$4=="bb_common_bufsiz1" { if ($2 != "00000100") exit 1; found=1 } END { if (!found) exit 1 }'
  python3 -B "$HERE/tools/elf-to-flat.py" "$BUILD_DIR/busybox.elf" \
    "$BUILD_DIR/busybox.bflt" --stack 3072 --max-ram 24576
  cp "$D/include/applet_tables.h" "$BUILD_DIR/applet-tables.h"
}
if [[ "$MODE" == all || "$MODE" == recovery ]]; then build_recovery; fi
if [[ "$MODE" == all || "$MODE" == busybox ]]; then build_busybox; fi
(cd "$BUILD_DIR"; for f in init.bflt initramfs.cpio busybox.bflt; do
  [[ ! -f "$f" ]] || sha256sum "$f"; done) > "$BUILD_DIR/SHA256SUMS"
cat "$BUILD_DIR/SHA256SUMS"
