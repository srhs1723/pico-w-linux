# Validation of the public V6-lowram source rebuild

UTC date: 2026-12-31. The public release is a source rebuild with generic
build metadata and an independently rebuilt BusyBox using UTC metadata. The
exact image below was tested in the functional RP2040 model. A distinct earlier
V6-lowram image was physically boot-tested; these exact public bytes were not
flashed by this validation.

## Exact artifact identities

| Item | SHA-256 |
| --- | --- |
| Public UF2 | 6cf6641f791c939f701541836c3788e133e4661661efc90a5aa5fd86d6fb29d1 |
| Combined raw image | 9e8396de67edb2c2c7f5a2ec6b282c092cce12044f5a264c8752aa96d1c759a4 |
| Linked vmlinux | d33cea56440b9f71d1134cfaca322b04b9431d149d7d6ad67d3adca2c630cb19 |
| Embedded source-built BusyBox bFLT | 50d1550c3ebb4791859393676071531028081434ceed2926cd8ecd7da6c8d40b |

## Measured acceptance results

| Check | Observed result |
| --- | --- |
| Portable format and output-parser unit tests | 9/9 passed |
| Real firmware core shell tests | 14/14 passed |
| Native unprivileged XIP entry | 0x1008a090 |
| Native user code pages reached | 21 |
| True sys_execve / sys_vfork calls | 7 / 7 |
| Flash and physical SRAM limits | 2 MiB / 264 KiB |
| Linux managed RAM | 196 KiB |
| Free pages at first idle shell / after test completion | 44 KiB / 36 KiB |
| MemFree / MemAvailable while child cat reads meminfo | 16 KiB / 12 KiB |
| Minimum observed remaining distance of user stack from static storage | 1120 bytes in this workload |
| Flash unchanged during runtime | Yes |
| OOM / kernel panic in core suite | None |
| Real USB CDC setup and Hush input/output | Passed |

All individual core cases passed:

1. Hush variable expansion, for loop and branching.
2. Integer arithmetic, printf and test.
3. Builtin true/false.
4. Native Linux uname.
5. Root directory listing.
6. Current working directory.
7. File creation, append and readback.
8. Linux procfs memory reporting.
9. Modeled ADC content.
10. File removal.
11. Real BusyBox multicall identity, with exec syscall.
12. Native nested Hush child, with exec syscall.
13. PID 1 exit guard.
14. PID 1 exec-replacement guard.

The separately run full suite passed its first 12 actual operations, entered
the genuine Linux pipe syscalls and stopped at out_of_memory while attempting
the two-process pipeline, with 8 KiB free. It exited 2. The current stock-memory
build is therefore not represented as having working multiprocess pipelines
or command substitution. This is a real known limit, not a passing test.

The measurements above are aggregate outcomes only. Running the scripts
recreates complete test evidence locally; private traces, build-host paths,
and identifying metadata are not included.
