#!/usr/bin/env bash
# Builds the example applications that have their own plug-ins, runs them, and compares what they print:
#   - examples/hello, a plug-in and its host.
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

together "build_plugin hello_plugin" "build_program hello_host.main hello_host"

# --- A plug-in and its host ---

[ "$("$work/hello_host" "$work/hello_plugin.wasm" Ada)" = 'Hello, Ada!' ] || fail "the program hello_host"
echo "ok: hello"
