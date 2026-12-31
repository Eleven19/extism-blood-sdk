#!/usr/bin/env bash
# Puts Wasmtime's C API for this computer into core/vendor, where core/package.blood looks for it.
# Uses the archives in dist, and makes them first if they are not there.
set -euo pipefail
cd "$(dirname "$0")/.."

case "$(uname -s)-$(uname -m)" in
  Darwin-arm64) target=macos-arm64 ;;
  Linux-x86_64) target=linux-x64 ;;
  *) echo "there is no archive for $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
version=$(sed -n 's/^version=//p' scripts/repack_wasmtime.sh)-$(sed -n 's/^revision=//p' scripts/repack_wasmtime.sh)
archive=wasmtime-$version-$target.tar.gz
grep -q " $archive\$" dist/SHA256SUMS 2>/dev/null && [ -f "dist/$archive" ] || scripts/repack_wasmtime.sh dist
(cd dist && grep " $archive\$" SHA256SUMS | shasum -a 256 -c -)
rm -rf core/vendor
mkdir -p core/vendor
tar xzf "dist/$archive" -C core/vendor
