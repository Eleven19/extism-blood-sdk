#!/usr/bin/env bash
# Builds the example applications that have their own plug-ins, runs them, and compares what they print:
#   - examples/hello, a plug-in and its host;
#   - examples/market, a marketplace of plug-ins that use each other.
set -euo pipefail
cd "$(dirname "$0")/.."

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

fail() {
  echo "FAIL: $1" >&2
  exit 1
}

# Builds the plug-in $1 as $work/$1.wasm.
build_plugin() { blood build "$1" --target wasm32-unknown-unknown --emit cdylib -o "$work/$1.wasm"; }

# Builds the program that starts at $1 as $work/$2.
build_program() { blood build "$1" -o "$work/$2"; }

# Runs the commands $1... at the same time, and fails if one of them fails.
together() {
  local jobs=() job command
  for command in "$@"; do
    # shellcheck disable=SC2086 # The words of the command are its arguments.
    $command &
    jobs+=($!)
  done
  for job in "${jobs[@]}"; do wait "$job" || fail "a build failed"; done
}

together "build_plugin hello_plugin" "build_program hello_host.main hello_host" \
  "build_plugin sailboats" "build_plugin jetskis" "build_plugin videos" \
  "build_plugin inventory" "build_plugin card" "build_plugin applepay" "build_plugin googlepay" "build_plugin paypal"

# --- A plug-in and its host ---

[ "$("$work/hello_host" "$work/hello_plugin.wasm" Ada)" = 'Hello, Ada!' ] || fail "the program hello_host"
echo "ok: hello"

# --- What each plug-in can ask of the marketplace ---

# The plug-in $1 must import exactly the functions $2 of the marketplace.
imports() {
  local found
  found=$("${PYTHON:-python3}" scripts/imports.py "$work/$1.wasm" extism:host/user)
  [ "$found" = "$2" ] || fail "$1 imports: $found"
}
imports sailboats "charge hold"
imports jetskis "charge hold"
imports videos "charge"
for plugin in inventory card applepay googlepay paypal; do imports "$plugin" ""; done
echo "ok: imports"
