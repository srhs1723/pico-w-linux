#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Cross-compile Linux NOMMU Thumb1; not bare-metal libc or host libc.
set -euo pipefail
: "${PICO_CC:?run userspace/build.sh}"
: "${PICO_SYSROOT:?run userspace/build.sh}"
: "${PICO_UCLIBC:?run userspace/build.sh}"
: "${PICO_XIP_LINKER:?run userspace/build.sh}"
G="$PICO_CC"
GI="$("$G" -print-file-name=include)"
GIF="$("$G" -print-file-name=include-fixed)"
FLAG=(-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft -fPIC
  -msingle-pic-base -mpic-register=r10 -mno-pic-data-is-text-relative
  -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-stack-protector
  -ffunction-sections -fdata-sections -D__linux__=1 -D__unix__=1
  -D__uClinux__=1 -nostdinc -isystem "$PICO_SYSROOT/usr/include")
[[ -d "$GI" ]] && FLAG+=(-isystem "$GI")
[[ -d "$GIF" ]] && FLAG+=(-isystem "$GIF")
for a in "$@"; do
  case "$a" in
    -r|-Wl,-r) exec "$G" "$@" "${FLAG[@]}" -nostdlib ;;
    -c|-S|-E|-M|-MM|-fsyntax-only|-dumpmachine|-dumpversion|-dumpfullversion|-print*|--version|--help|-v)
      if [[ "$a" == -v && $# != 1 ]]; then continue; fi
      exec "$G" "$@" "${FLAG[@]}" ;;
  esac
done
# BusyBox Kbuild probes libm by default. Integer-only uClibc is deliberate.
# Actual undefined symbols still cause hard linker failure.
LINK_ARGS=()
for a in "$@"; do
  [[ "$a" == -lm ]] && continue
  LINK_ARGS+=("$a")
done
exec "$G" "$PICO_UCLIBC/lib/crt1.o" "${LINK_ARGS[@]}" "${FLAG[@]}"   -nostdlib -static -Wl,-T,"$PICO_XIP_LINKER",--emit-relocs,--gc-sections,--no-undefined   -L"$PICO_SYSROOT/usr/lib" -L"$PICO_UCLIBC/lib"   -Wl,--start-group "$PICO_UCLIBC/lib/libc.a" -lgcc -Wl,--end-group
