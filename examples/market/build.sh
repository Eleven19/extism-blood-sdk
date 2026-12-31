#!/usr/bin/env bash
# Builds the marketplace: the plug-ins, the program and the contract check, all in examples/market/dist/.
set -euo pipefail
cd "$(dirname "$0")/../.."
dist=examples/market/dist
jobs=()
for plugin in inventory sailboats jetskis videos card applepay googlepay paypal; do
  blood build "$plugin" --target wasm32-unknown-unknown --emit cdylib -o "$dist/$plugin.wasm" &
  jobs+=($!)
done
blood build market.main -o "$dist/market" &
jobs+=($!)
blood build market.testing.main -o "$dist/market-check" &
jobs+=($!)
# `wait` with one job gives its exit status, so a build that fails stops this script.
for job in "${jobs[@]}"; do wait "$job"; done
