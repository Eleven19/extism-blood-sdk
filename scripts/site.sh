#!/usr/bin/env bash
# Builds the documentation site:
#   scripts/site.sh                              serves it on http://localhost:8080
#   scripts/site.sh --out DIR --base /PATH       writes it to DIR, for a server that has it at /PATH
set -euo pipefail
cd "$(dirname "$0")/.."

args=()
while [ $# -gt 0 ]; do
  # The site program runs in site/, so make the path of the output absolute.
  if [ "$1" = --out ] && [ $# -gt 1 ]; then
    mkdir -p "$2"
    args+=(--out "$(cd "$2" && pwd)")
    shift 2
  else
    args+=("$1")
    shift
  fi
done
cd site
exec blood run -- ${args[@]+"${args[@]}"}
