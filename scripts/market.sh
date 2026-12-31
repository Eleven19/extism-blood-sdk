#!/usr/bin/env bash
# Builds the example applications that have their own plug-ins, runs them, and compares what they print:
#   - examples/hello, a plug-in and its host;
#   - examples/market, a marketplace of plug-ins that use each other;
#   - docs/kayaks, a new plug-in for the marketplace, with the steps of docs/rental.md.
set -euo pipefail
cd "$(dirname "$0")/.."

work=$(mktemp -d)
work=$(cd "$work" && (pwd -W 2>/dev/null || pwd))
trap 'rm -rf "$work"' EXIT
python=${PYTHON:-python3}

fail() {
  echo "FAIL: $1" >&2
  exit 1
}

examples/hello/run.sh >"$work/hello.txt" &
hello=$!
examples/market/build.sh || fail "the build of the marketplace"
wait "$hello" || fail "the build of examples/hello"

# --- A plug-in and its host ---

[ "$(tail -n 1 "$work/hello.txt" | tr -d '\r')" = 'Hello, Ada!' ] || fail "the program hello_host"
echo "ok: hello"

# The rest works in a copy of the repository, because it changes files.
mkdir "$work/copy"
git ls-files -z --cached --others --exclude-standard | tar --null -T - -cf - | tar xf - -C "$work/copy"
cp -R examples/market/dist "$work/copy/examples/market/dist"
cd "$work/copy"
dist=examples/market/dist
plan=examples/market/market.json

# --- What each plug-in can ask of the marketplace ---

# The plug-in $1 must import exactly the functions $2 of the marketplace.
imports() {
  local found
  found=$("$python" scripts/imports.py "$dist/$1.wasm" extism:host/user | tr -d '\r')
  [ "$found" = "$2" ] || fail "$1 imports: $found"
}
imports sailboats "charge hold"
imports jetskis "charge hold"
imports videos "charge"
for plugin in inventory card applepay googlepay paypal; do imports "$plugin" ""; done
echo "ok: imports"

# --- The contract check ---

# Prints one line for each plug-in of the plan: its module and its config, with tabs between them.
plugs() {
  "$python" - "$plan" <<'PYTHON'
import json, sys
plan = json.load(open(sys.argv[1]))
for plug in [plan["inventory"], *plan["rentals"], *plan["payments"]]:
    print(plug["module"], *(f"{name}={value}" for name, value in plug.get("config", {}).items()), sep="\t")
PYTHON
}
count=0
while IFS=$'\t' read -r -a words; do
  line=$("$dist/market-check" "examples/market/${words[0]}" "${words[@]:1}") || fail "${words[*]}: $line"
  count=$((count + 1))
done < <(plugs | tr -d '\r')
[ "$count" -eq 11 ] || fail "the contract check of $count plug-ins, and the plan has 11"
# A card without its config is not a correct plug-in.
if "$dist/market-check" "$dist/card.wasm" >/dev/null; then fail "the contract check accepts a card without a config"; fi
echo "ok: the contract check"

# --- A session of the marketplace ---

"$dist/market" "$plan" <examples/market/session/commands.txt >"$work/session.txt" 2>"$work/errors.txt" ||
  fail "the session: $(cat "$work/errors.txt")"
diff -u <(tr -d '\r' <examples/market/session/output.txt) <(tr -d '\r' <"$work/session.txt") || fail "the output of the session"
[ ! -s "$work/errors.txt" ] || fail "the standard error: $(cat "$work/errors.txt")"
echo "ok: the session"

# The "Try it" of docs/marketplace.md: a plan without the line of one rental plug-in.
# shellcheck disable=SC2016 # The backticks are Markdown.
removed=$(sed -n 's/^Remove the line of `\([a-z]*\)` from `market.json`.*/\1/p' docs/marketplace.md | tr -d '\r')
grep -v "dist/$removed.wasm" "$plan" >examples/market/fewer.json
echo offers | "$dist/market" examples/market/fewer.json >"$work/session.txt" || fail "the plan without $removed"
if grep -q "^$removed/" "$work/session.txt"; then fail "the plan without $removed still has it"; fi
echo "ok: a plan with one line less"

# --- Plug-ins that do not work ---

# Adds the plug-in in the JSON $1 to the rentals of the plan $2, and prints the new plan.
with_rental() {
  "$python" - "$1" "$2" <<'PYTHON'
import json, sys
plan = json.load(open(sys.argv[2]))
plan["rentals"].append(json.loads(sys.argv[1]))
print(json.dumps(plan))
PYTHON
}
echo "this is not Wasm" >"$dist/broken.wasm"
with_rental '{"module": "dist/broken.wasm"}' "$plan" >examples/market/broken.json
"$dist/market" examples/market/broken.json <examples/market/session/commands.txt >"$work/session.txt" 2>"$work/errors.txt" ||
  fail "the session with a bad plug-in: $(cat "$work/errors.txt")"
diff -u <(tr -d '\r' <examples/market/session/output.txt) <(tr -d '\r' <"$work/session.txt") || fail "a bad plug-in changes the others"
grep -q "^not used: examples/market/dist/broken.wasm: it does not load" "$work/errors.txt" || fail "the bad plug-in has no message"
[ "$(wc -l <"$work/errors.txt")" -eq 1 ] || fail "the standard error: $(cat "$work/errors.txt")"

# Without an inventory, or without a payment plug-in that works, the program stops.
stops() {
  if "$dist/market" "$1" </dev/null 2>"$work/errors.txt"; then fail "$1 does not stop the program"; fi
  grep -q "$2" "$work/errors.txt" || fail "$1: $(cat "$work/errors.txt")"
}
echo '{"inventory": {"module": "dist/broken.wasm"}, "rentals": [], "payments": [{"module": "dist/paypal.wasm"}]}' \
  >examples/market/no-inventory.json
echo '{"inventory": {"module": "dist/inventory.wasm"}, "rentals": [], "payments": [{"module": "dist/broken.wasm"}]}' \
  >examples/market/no-payment.json
stops examples/market/no-inventory.json "broken.wasm: it does not load"
stops examples/market/no-payment.json "no payment plug-in that works"
stops examples/market/missing.json "missing.json"
echo "ok: plug-ins that do not work"

# --- A new plug-in, with the same marketplace ---

hash_of() { shasum -a 256 "$1" 2>/dev/null || sha256sum "$1"; }
exe=""
[ -f "$dist/market.exe" ] && exe=.exe
before=$(hash_of "$dist/market$exe")

mkdir examples/market/kayaks
cp docs/kayaks/*.blood examples/market/kayaks/
"$python" - workspace.blood <<'PYTHON'
import sys
path = sys.argv[1]
text = open(path).read()
member = '"examples/market/jetskis", '
assert member in text
open(path, "w").write(text.replace(member, member + '"examples/market/kayaks", '))
PYTHON
docs/kayaks/build.sh || fail "the new plug-in"
blood lint kayaks || fail "the code of the new plug-in"
with_rental "$(tr -d '\r' <docs/kayaks/line.json)" "$plan" >"$work/market.json"
cp "$work/market.json" "$plan"
printf '%s\n' offers "book kayaks/river 3 Ada visa pay.number=4242424242424242" | "$dist/market" "$plan" | tr -d '\r' >"$work/session.txt"
grep -q '^kayaks/river .* 15.00 per hour  4 left$' "$work/session.txt" || fail "the new offer: $(cat "$work/session.txt")"
[ "$(tail -n 1 "$work/session.txt")" = 'booked b-1: River kayak, 3 hours, 45.00, receipt visa-1' ] ||
  fail "the new booking: $(cat "$work/session.txt")"
[ "$(hash_of "$dist/market$exe")" = "$before" ] || fail "the program changed"
echo "ok: a new plug-in without a new program"
