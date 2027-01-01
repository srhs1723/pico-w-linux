#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -Eeuo pipefail
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
ROOT="$(dirname -- "$HERE")"
export LC_ALL=C TZ=UTC PYTHONDONTWRITEBYTECODE=1
BUILD="${BUILD_DIR:-$ROOT/build}"
mkdir -p -- "$BUILD"
BUILD="$(cd -- "$BUILD" && pwd -P)"
SRC="$BUILD/linux-4.4.302-rp2040"
MANIFEST="$HERE/patches/source-delta.json"
ARCHIVE_SHA='35017bb40b604e0b577fc2b87e727632b46608a2ba3a4f5858b9177f58f376b3'
URL='https://cdn.kernel.org/pub/linux/kernel/v4.x/linux-4.4.302.tar.xz'
case "$BUILD" in *[[:space:]]*) echo 'Use a build directory without whitespace.' >&2; exit 2;; esac
# Source must reside on a case-sensitive POSIX filesystem with actual symlinks.
P="$(mktemp -d "$BUILD/.fscheck.XXXXXX")"
trap 'rm -f -- "$P/a" "$P/A" "$P/link"; rmdir -- "$P" 2>/dev/null || true' EXIT
printf 'a' > "$P/a"
printf 'A' > "$P/A"
test "$(cat "$P/a")" = a && ln -s a "$P/link" && test -L "$P/link" || {
  echo 'A POSIX filesystem supporting distinct case and symlinks is required; use ext4 or equivalent.' >&2; exit 2;
}
rm -f -- "$P/a" "$P/A" "$P/link"; rmdir -- "$P"; trap - EXIT
if [[ -e "$SRC" ]]; then
  echo 'Existing source tree will not be overwritten. Verifying its contents.'
  python3 -B "$HERE/scripts/tree-verify.py" "$SRC" "$MANIFEST"
  echo "$SRC"; exit 0
fi
mkdir -p "$BUILD/downloads"
if [[ -n "${LINUX_ARCHIVE:-}" ]]; then
  ARCHIVE="$(realpath -- "$LINUX_ARCHIVE")"
elif [[ -f "$HERE/upstream/linux-4.4.302.tar.xz" ]]; then
  ARCHIVE="$HERE/upstream/linux-4.4.302.tar.xz"
else
  ARCHIVE="$BUILD/downloads/linux-4.4.302.tar.xz"
  if [[ ! -f "$ARCHIVE" ]]; then
    partial="$ARCHIVE.download"
    test ! -e "$partial" || { echo "Existing partial download: $partial" >&2; exit 2; }
    curl --fail --location --proto '=https' --output "$partial" "$URL"
    printf '%s  %s\n' "$ARCHIVE_SHA" "$partial" | sha256sum -c -
    mv -T -- "$partial" "$ARCHIVE"
  fi
fi
printf '%s  %s\n' "$ARCHIVE_SHA" "$ARCHIVE" | sha256sum -c -
# Check patch identities before making a source tree.
python3 -B - "$HERE/patches" <<'PY'
import hashlib,json,pathlib,sys
d=pathlib.Path(sys.argv[1]);j=json.loads((d/'source-delta.json').read_text())
expected=[x['file'] for x in j['patches']]
assert (d/'series').read_text().splitlines()==expected
for x in j['patches']:
 p=d/x['file']
 assert p.parent==d and hashlib.sha256(p.read_bytes()).hexdigest()==x['sha256'],'patch mismatch '+str(p)
PY
# The upstream archive is trusted only after matching its pinned SHA-256.
WORK="$(mktemp -d "$BUILD/.linux-extract.XXXXXX")"
echo "Extracting verified Linux source in $WORK"
tar --extract --xz --no-same-owner --no-same-permissions --anchored --exclude-from="$HERE/upstream/SYMLINKS.tar-exclude" --file "$ARCHIVE" --directory "$WORK"
python3 -B "$HERE/scripts/restore-symlinks.py" "$WORK" "$HERE/upstream/SYMLINKS.json"
D="$WORK/linux-4.4.302"
while IFS= read -r p; do
  (cd -- "$D"; patch --batch --forward --fuzz=0 --no-backup-if-mismatch -p1 -i "$HERE/patches/$p")
done < "$HERE/patches/series"
python3 -B "$HERE/scripts/tree-verify.py" "$D" "$MANIFEST"
mv -T -- "$D" "$SRC"
rmdir -- "$WORK"
echo "Prepared source: $SRC"
