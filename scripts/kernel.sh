#!/usr/bin/env bash
# Writes Extism's kernel, a small Wasm module, as the C array core/kernel.h.
#   scripts/kernel.sh            writes the file
#   scripts/kernel.sh --check    fails if the file is different
set -euo pipefail
cd "$(dirname "$0")/.."

version=1.42.0
sha256=d1389b31abecf23eec65b4430d86f99f736aeb05c40948dbbe2f88cb17815803
work=$(mktemp -d)
work=$(cd "$work" && (pwd -W 2>/dev/null || pwd))
trap 'rm -rf "$work"' EXIT

curl -fsSL --retry 3 --retry-all-errors -o "$work/kernel.wasm" \
  "https://raw.githubusercontent.com/extism/extism/v$version/runtime/src/extism-runtime.wasm"
if command -v shasum >/dev/null; then
  echo "$sha256  $work/kernel.wasm" | shasum -a 256 -c - >&2
else
  echo "$sha256  $work/kernel.wasm" | sha256sum -c - >&2
fi
{
  echo "// The kernel of Extism v$version, runtime/src/extism-runtime.wasm, not changed."
  echo "// Copyright 2022 Dylibso, Inc. BSD-3-Clause, see THIRD-PARTY-NOTICES.md."
  echo "// SHA-256 $sha256. Written by scripts/kernel.sh."
  echo "static const unsigned char KERNEL[] = {"
  od -An -v -tu1 "$work/kernel.wasm" | tr -s ' ' ',' | sed '/^,*$/d; s/^,/  /; s/,*$/,/'
  echo "};"
} >"$work/kernel.h"
if [ "${1:-}" = --check ]; then
  diff "$work/kernel.h" core/kernel.h
else
  cp "$work/kernel.h" core/kernel.h
fi
