#!/usr/bin/env bash
# Builds the plug-in and its host, and runs them.
set -euo pipefail
cd "$(dirname "$0")/../.."
blood build hello_plugin --target wasm32-unknown-unknown --emit cdylib -o dist/hello_plugin.wasm
blood build hello_host.main -o dist/hello_host
dist/hello_host dist/hello_plugin.wasm Ada
