# V7-lowram exact RP2040 model validation

The exact packaged V7 UF2 SHA-256 is `22477545ca5ab31254b7a3f8d5696e33d019de5d3cc0e6cc86c2a63371650956`. Its raw flash image SHA-256 is `a834761cebf0b186d5c337fd446a3c3865c444bbd2e3301b57295077a02a115c`. The 38-app compact BusyBox bFLT is `5c68804614879ad536a8faa2d1bfabefaaae5e90ada8513e40d7902e76966aa4`.

Linked kernel ELF SHA-256: `5ac3abd600d81f9d1ccda9d662bc5923ba35fe032026aebf34b8f523746ed0bc`.

Exact V7 firmware passed native Thumb-1, ELF, bFLT XIP, DTB and UF2 byte-reconstruction audits, plus exact RP2040 model suites: core 14/14, full 16/16, shell 10/10, files 9/9, compact 11/11, applets 3/3, repeat 13/13 and deep 6/6 (82/82 checks across eight independent model boots, including repeated checks). Bounded two-stage pipelines and command substitution passed in the model. Three-stage pipelines can still OOM; minimum observed uname -a NOFORK stack headroom was 108 bytes.

Exact compact V7 model: 196 KiB managed, idle 56 KiB free, memory-reporting child 32 KiB free / 28 KiB available, full suite minimum 28 KiB free. These are modeled measurements, not physical results.

RP2040 model testing is not physical hardware verification.

## Separate physical verification

Exact public V7 UF2 SHA-256 22477545ca5ab31254b7a3f8d5696e33d019de5d3cc0e6cc86c2a63371650956 physically booted stock Pico W on 2027-01-01 UTC: USB CDC 2e8a:000a, native Linux armv6ml, BusyBox list exactly 38 applets, basename/dirname, two-stage printf to wc pipeline (4 bytes), command substitution, for loop, ADC raw readings, and /proc/meminfo passed. df executed with an empty mount-table result; its model check verifies only its header, not filesystem capacity. No panic observed; serial released. This does not establish arbitrary multistage pipelines, calibrated ADC, or general POSIX completeness.

Actual V7 physical memory-reporting child: 196 KiB managed, 36 KiB free / 32 KiB available, versus V6 physical 20 KiB free / 16 KiB available in the corresponding test.
