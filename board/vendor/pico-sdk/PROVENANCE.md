# Raspberry Pi Pico SDK source subset

- Upstream: https://github.com/raspberrypi/pico-sdk
- Release tag: `2.2.0`
- Commit: `a1438dff1d38bd9c65dbd693f0e5db4b9ae91779`
- Original source archive: https://codeload.github.com/raspberrypi/pico-sdk/tar.gz/a1438dff1d38bd9c65dbd693f0e5db4b9ae91779
- Original archive SHA-256: `440c8a3b2078ede71c700631da273a4b06cb784f2171d1466785f3bdeca67217`

Only the generic 03h boot2, its linker/checksum/assembly helpers, and the
register headers needed by this standalone RP2040 board build are vendored.
Files listed in `SHA256SUMS` are unmodified from that pinned SDK archive.
License: upstream BSD-3-Clause, see `LICENSE.TXT`. The generic read-only
boot2 avoids changing flash protection/status registers.
