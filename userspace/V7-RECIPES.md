# Pico W native Linux BusyBox v1.1 (internal V7) userspace profiles

Both are actual ARMv6-M Thumb-1 source-built BusyBox1.36.1 Hush/XIP bFLT,
not bare-metal shells or emulator substitutes. Reuse same corresponding
source archives/configs, same original two uClibc and four BusyBox patches,
same real ARM Linux EABI/PIC r10 userspace runner and strict ELF→bFLT converter
in this repository under userspace/. Only the BusyBox Kconfig selection differs.
Existing source/config/reference and V6 physical artifact preserved.

- Published reference/busybox.bflt (compact): 129880 bytes,
  SHA256 5c68804614879ad536a8faa2d1bfabefaaae5e90ada8513e40d7902e76966aa4.
  Native linked ELF SHA8fca2606c550715fdc1134340a5b5e6d43775cc3fcbd38e3e5aad719fa97ed9e.
  Text125648, initialized data3548, BSS1292, stack3072, GOT616, RAM relocs155;
  estimated static mapping8192 bytes, before actual argument/environment
  variation. 38 compiled applets.
  Adds basename, dirname, mv, rmdir, ln, readlink, chmod, cut, uniq, tee,
  sync, printenv, which, cmp, df to original23.
- Historical broad development model candidate (not a shipped reference
  payload or selectable config in this repository): 169308 bytes,
  SHA256 40696c7261effd11ea7c3c54745def120300fc599568eb2e7af477701f283ee5.
  Native linked ELF SHA430d4891139725df4d52463a485955303b7a2b9c796b1ad3ac5af7db118336fc.
  Text164016, initialized data4532, BSS1748, stack3072, GOT833, RAM relocs174;
  estimated static mapping12288 bytes. 48 compiled applets.
  Adds all compact new commands plus date, dmesg, env, hexdump, mount,
  umount, ps, sed, sort, tr.
- Both keep existing general Hush scripting, loops/functions, real vars,
  integer math, printf/test, nofork/standalone dispatch, and newly enable
  HUSH_BASH_COMPAT, BRACE_EXPANSION, LINENO_VAR, GETOPTS, ULIMIT, MODE_X, TIMES.
  No large readline/history buffers. Genuine source userland supports
  shell syntax but stock 264KiB SRAM limits dynamic workloads.
- Both retain tested 3072B user stack request, 256B shared BusyBox buffer,
  1KiB copy buffer, 512B libc dirent buffer, integer-only libc/printf,
  no runtime/baked text relocations. XIPFS shell aliases /bin/sh and
  /bin/hush to /bin/busybox share one inode. Other applets are callable as
  normal Hush standalone command names or explicit /bin/busybox COMMAND;
  not each an absolute /bin/COMMAND link, avoiding RAM dentry overhead.

Rebuild the published compact profile using configs/busybox.config and
userspace/build.sh (BUSYBOX_PROFILE=v7-compact, the default). The broad
model candidate is recorded for historical comparison, not the default
or a supported release. Build evidence: native target ARM EABI5 and Thumb-1 actual readelf, no undefined symbols, bFLT headers,
GOT and reloc verified by existing strict converter. Source code actual
upstream unchanged except retained published patches. UTC SOURCE_DATE_EPOCH
1798724220; local compiler path normalized to arm-none-eabi- in config.
No host installation, internal SSD writes, flash or hardware access by
userspace agent.

Independent broad exact linked model reported full16/16 including actual
native pipe and substitution, core14/14, Hush10/10, files9/9, text11/11,
repeat13/13, appletlist48. Default dmesg exhausted RAM at that test phase;
not a claim every broad applet passed. Physical and compact results are
controller/model agents' separate reports.
