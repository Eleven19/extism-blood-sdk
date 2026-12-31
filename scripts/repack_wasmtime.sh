#!/usr/bin/env bash
# Repacks Wasmtime's C API for `Ffi.archives` of Blood, which accepts `.tar.gz` but not `.tar.xz`:
#   scripts/repack_wasmtime.sh [OUT_DIR]     writes the archives and SHA256SUMS to OUT_DIR (dist)
#
# The input is the official release, checked by SHA-256. The output has the same bytes each time, so
# anybody can compare it with the archives of our release. (Another version of zlib can pack the same
# files into different bytes.)
set -euo pipefail

version=48.0.12
revision=1
out=${1:-dist}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Repacks the official platform $1 with the SHA-256 $2 as the Blood target $3.
repack() {
  local name="wasmtime-v$version-$1-c-api"
  curl -fsSL --retry 3 --retry-all-errors -o "$work/$1.tar.xz" \
    "https://github.com/bytecodealliance/wasmtime/releases/download/v$version/$name.tar.xz"
  echo "$2  $work/$1.tar.xz" | shasum -a 256 -c - >&2
  python3 -I - "$work/$1.tar.xz" "$name" "$work/wasmtime-$version-$revision-$3.tar.gz" <<'PYTHON'
import gzip, io, sys, tarfile

source, top, target = sys.argv[1:]
wanted = ("include/", "lib/libwasmtime.a", "LICENSE")
with tarfile.open(source) as old, open(target, "wb") as raw:
    files = {}
    for member in old:
        name = member.name.removeprefix(top + "/")
        if member.isfile() and name.startswith(wanted):
            files[name] = old.extractfile(member).read()
    for name in ("include/wasmtime.h", "lib/libwasmtime.a", "LICENSE"):
        if name not in files:
            sys.exit(f"{source}: no {name}")
    with gzip.GzipFile("", "wb", 9, raw, mtime=0) as packed:
        with tarfile.open(fileobj=packed, mode="w", format=tarfile.USTAR_FORMAT) as new:
            for name in sorted(files):
                info = tarfile.TarInfo(name)
                info.size = len(files[name])
                info.mode = 0o644
                new.addfile(info, io.BytesIO(files[name]))
PYTHON
}

# At the same time, because each one takes some seconds.
repack aarch64-macos 68d78134443917d4b57c32c5c899f48a78d0c0916c82f12e448ee52ada45876d macos-arm64 &
macos=$!
repack x86_64-linux 90dc896b79480ac4725cad43cb2a3b9173eaf7501e3bdae919dc1c285723455c linux-x64 &
linux=$!
wait "$macos"
wait "$linux"

(cd "$work" && shasum -a 256 wasmtime-*.tar.gz >SHA256SUMS)
mkdir -p "$out"
cp "$work"/wasmtime-*.tar.gz "$work/SHA256SUMS" "$out/"
cat "$out/SHA256SUMS"
