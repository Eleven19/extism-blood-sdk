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
  "build_program market.main market" "build_program market.testing.main market-check" \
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

# --- The contract check ---

# A folder with the plan and the plug-ins, as a person has it.
mkdir "$work/shop" "$work/shop/dist"
cp examples/market/market.json "$work/shop/"
cp "$work"/{sailboats,jetskis,videos,inventory,card,applepay,googlepay,paypal}.wasm "$work/shop/dist/"

# Prints one line for each plug-in of the plan $1: its module and its config, with tabs between them.
plugs() {
  "${PYTHON:-python3}" - "$1" <<'PYTHON'
import json, sys
plan = json.load(open(sys.argv[1]))
for plug in [plan["inventory"], *plan["rentals"], *plan["payments"]]:
    print(plug["module"], *(f"{name}={value}" for name, value in plug.get("config", {}).items()), sep="\t")
PYTHON
}
count=0
while IFS=$'\t' read -r -a words; do
  line=$("$work/market-check" "$work/shop/${words[0]}" "${words[@]:1}") || fail "${words[*]}: $line"
  count=$((count + 1))
done < <(plugs "$work/shop/market.json")
[ "$count" -eq 11 ] || fail "the contract check of $count plug-ins, and the plan has 11"
# A card without its config is not a correct plug-in.
if "$work/market-check" "$work/card.wasm" >/dev/null; then fail "the contract check accepts a card without a config"; fi
echo "ok: the contract check"

# --- A session of the marketplace ---

# One more rental is not a plug-in.
echo "this is not Wasm" >"$work/shop/dist/broken.wasm"
"${PYTHON:-python3}" - examples/market/market.json "$work/shop/market.json" <<'PYTHON'
import json, sys
plan = json.load(open(sys.argv[1]))
plan["rentals"].append({"module": "dist/broken.wasm"})
json.dump(plan, open(sys.argv[2], "w"))
PYTHON

"$work/market" "$work/shop/market.json" >"$work/session.txt" 2>"$work/errors.txt" <<'COMMANDS' || fail "the session: $(cat "$work/errors.txt")"
offers
methods
book jetskis/sport 2 Ada visa pay.number=4242424242424242
book jetskis/sport 2 Ada visa licence=NO-123 pay.number=6011111111111117
book jetskis/sport 2 Ada discover licence=NO-123 pay.number=6011111111111117
book jetskis/sport 1 Ben paypal licence=NO-456 pay.email=ben@example.com
return b-3
book jetskis/sport 1 Ben paypal licence=NO-456 pay.email=ben@example.com
book videos/night-tide 1 Cy applepay pay.token=apple-test-token
terms sailboats/day-sailer
terms videos/night-tide
COMMANDS
cat >"$work/expected.txt" <<'SESSION'
sailboats/day-sailer    Day sailer, 6 m          250.00 per day   2 left
sailboats/cruiser       Cruiser, 11 m            900.00 per day   1 left
jetskis/sport           Sport jet ski             90.00 per hour  1 left    needs licence
videos/night-tide       Night Tide                 4.00 per night
visa        Visa              needs pay.number
mastercard  Mastercard        needs pay.number
amex        American Express  needs pay.number
discover    Discover          needs pay.number
applepay    Apple Pay         needs pay.token
googlepay   Google Pay        needs pay.token
paypal      PayPal            needs pay.email
refused: a licence is necessary
refused: this is not a Visa card
booked b-3: Sport jet ski, 2 hours, 180.00, receipt discover-1
refused: no unit is free
returned
booked b-5: Sport jet ski, 1 hour, 90.00, receipt paypal-1
booked b-6: Night Tide, 1 night. Your code is VIDEOS-applepay-1, 4.00, receipt applepay-1
Day sailer, 6 m: bring a sailing licence, and come back before sunset.
this offer has no terms
SESSION
diff -u "$work/expected.txt" "$work/session.txt" || fail "the output of the session"
grep -q "^not used: $work/shop/dist/broken.wasm: it does not load" "$work/errors.txt" || fail "the bad plug-in has no message"
[ "$(wc -l <"$work/errors.txt")" -eq 1 ] || fail "the standard error: $(cat "$work/errors.txt")"
echo "ok: the session"

# The program stops without an inventory, and without a payment plug-in that works.
stops() {
  if "$work/market" "$work/shop/$1" </dev/null 2>"$work/errors.txt"; then fail "$1 does not stop the program"; fi
  grep -q "$2" "$work/errors.txt" || fail "$1: $(cat "$work/errors.txt")"
}
echo '{"inventory": {"module": "dist/broken.wasm"}, "rentals": [], "payments": [{"module": "dist/paypal.wasm"}]}' >"$work/shop/no-inventory.json"
echo '{"inventory": {"module": "dist/inventory.wasm"}, "rentals": [], "payments": [{"module": "dist/broken.wasm"}]}' >"$work/shop/no-payment.json"
stops no-inventory.json "broken.wasm: it does not load"
stops no-payment.json "no payment plug-in that works"
stops missing.json "missing.json"
echo "ok: the program stops"

# --- A new plug-in, with the same marketplace ---

hash_of() { shasum -a 256 "$1" 2>/dev/null || sha256sum "$1"; }
before=$(hash_of "$work/market")

# Follows docs/rental.md in a copy of the repository.
mkdir "$work/repository"
git ls-files -z --cached --others --exclude-standard | tar --null -T - -cf - | tar xf - -C "$work/repository"
(
  cd "$work/repository" && cp -R docs/kayaks examples/market/kayaks || exit 1
  "${PYTHON:-python3}" - workspace.blood <<'PYTHON'
import sys
path = sys.argv[1]
text = open(path).read()
member = '"examples/market/jetskis", '
assert member in text
open(path, "w").write(text.replace(member, member + '"examples/market/kayaks", '))
PYTHON
  blood lint kayaks && blood test kayaks && blood build kayaks --target wasm32-unknown-unknown --emit cdylib -o "$work/shop/dist/kayaks.wasm"
) || fail "the new plug-in"
"${PYTHON:-python3}" - "$work/shop/market.json" <<'PYTHON'
import json, sys
plan = json.load(open(sys.argv[1]))
plan["rentals"].append({"module": "dist/kayaks.wasm"})
json.dump(plan, open(sys.argv[1], "w"))
PYTHON
"$work/market-check" "$work/shop/dist/kayaks.wasm" || fail "the contract check of the new plug-in"
printf '%s\n' offers "book kayaks/river 3 Ada visa pay.number=4242424242424242" |
  "$work/market" "$work/shop/market.json" >"$work/session.txt" 2>/dev/null
grep -q '^kayaks/river .* 15.00 per hour  4 left$' "$work/session.txt" || fail "the new offer: $(cat "$work/session.txt")"
[ "$(tail -n 1 "$work/session.txt")" = 'booked b-1: River kayak, 3 hours, 45.00, receipt visa-1' ] ||
  fail "the new booking: $(cat "$work/session.txt")"
[ "$(hash_of "$work/market")" = "$before" ] || fail "the program changed"
echo "ok: a new plug-in without a new program"
