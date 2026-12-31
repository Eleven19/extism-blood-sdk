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
[ -f dist/SHA256SUMS ] || scripts/repack_wasmtime.sh dist
(cd dist && shasum -a 256 -c SHA256SUMS)
rm -rf core/vendor
mkdir -p core/vendor
tar xzf dist/wasmtime-*-"$target".tar.gz -C core/vendor
