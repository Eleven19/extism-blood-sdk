#!/usr/bin/env bash
# Tests the plug-in, builds it, and checks the finished module against the contract. Run it in the root of the repository.
set -euo pipefail
dist=examples/market/dist
blood test kayaks
blood build kayaks --target wasm32-unknown-unknown --emit cdylib -o "$dist/kayaks.wasm"
"$dist/market-check" "$dist/kayaks.wasm"
