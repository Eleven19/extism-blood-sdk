#!/usr/bin/env bash
# Runs Blood, Rust and C plug-ins in this SDK and in other Extism hosts, and compares the lines:
#   - libextism, which uses Wasmtime. Set LIBEXTISM to the directory that has extism.h and the library.
#   - the Extism CLI, which uses wazero. Set EXTISM if it is not on PATH.
# Without them, that part is skipped, but not in CI. The same is true for a Python without TLS 1.3, which PYTHON
# can replace. PDK can name a checkout of the PDK.
set -euo pipefail
cd "$(dirname "$0")/.."

pdk_commit=d833f53b280913634671d62ba78c04ab40dc6ed1
extism=${EXTISM:-extism}
python=${PYTHON:-python3}
libextism=${LIBEXTISM:-}
work=$(mktemp -d)
work=$(cd "$work" && (pwd -W 2>/dev/null || pwd))
is_win=0
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) is_win=1 ;; esac
servers=()
http_port=
https_port=

cleanup() {
  for server in ${servers[@]+"${servers[@]}"}; do
    kill "$server" 2>/dev/null || true
    wait "$server" 2>/dev/null || true
  done
  rm -rf "$work"
}
trap cleanup EXIT

fail() {
  echo "FAIL: $1" >&2
  exit 1
}

need() {
  [ -z "${CI:-}" ] || fail "$1 is missing"
  echo "skipped: $1 is missing"
}

# --- Programs and plug-ins ---

"$python" scripts/guest_fixtures.py "$work"

if [ -z "${PDK:-}" ]; then
  PDK=$work/pdk
  git init -q "$PDK"
  git -C "$PDK" fetch -q --depth 1 https://github.com/Eleven19/extism-blood-pdk "$pdk_commit"
  git -C "$PDK" checkout -q FETCH_HEAD
fi

# Build the pinned PDK examples with the SDK toolchain, even when the PDK pins an older one.
toolchain=$(sed -n 's/.*toolchain: "\([^"]*\)".*/\1/p' workspace.blood)
for plugin in greet count loud relay; do
  (cd "$PDK" && BLOOD_TOOLCHAIN="$toolchain" blood build "$plugin.$plugin" --target wasm32-unknown-unknown --emit cdylib -o "$work/$plugin.wasm") &
done
wait
for program in acceptance greet loud relay; do
  blood build "$program.main" -o "$work/$program" &
done
wait
# The plug-ins of the unit tests, in the text format.
tr -d '\r' <core/fixtures_tests.blood | awk '/^pub const EDGE/ { on = 1; sub(/.*r#"/, "") } on { end = sub(/"#$/, ""); print; if (end) exit }' \
  >"$work/edge.wasm"

if [ -n "$libextism" ]; then
  libextism=$(cd "$libextism" && (pwd -W 2>/dev/null || pwd))
  if [ "$is_win" -eq 1 ]; then
    "${BLOOD_CC:-clang}" --target=x86_64-pc-windows-msvc -Wall -Wextra -Werror -I"$libextism" scripts/reference.c \
      "$libextism/extism.dll.lib" -o "$work/reference.exe"
    cp "$libextism/extism.dll" "$work/"
  else
    "${BLOOD_CC:-cc}" -Wall -Wextra -Werror -I"$libextism" scripts/reference.c -L"$libextism" -lextism \
      -o "$work/reference"
  fi
else
  need "libextism (LIBEXTISM)"
fi

# --- Servers ---

# Starts scripts/server.py with the arguments $2..., and puts its port in the variable $1.
serve() {
  local file="$work/port-$1"
  "$python" scripts/server.py "${@:2}" >"$file" &
  servers+=($!)
  for _ in $(seq 100); do
    if [ -s "$file" ]; then break; fi
    sleep 0.1
  done
  [ -s "$file" ] || fail "a server did not start"
  printf -v "$1" %s "$(tr -d '\r' <"$file")"
}
serve http_port
url="http://127.0.0.1:$http_port"

# --- Comparison ---

# Writes the manifest $1.json for the plug-in $2, with the other fields $3.
manifest() { echo "{\"wasm\":[{\"path\":\"$work/$2.wasm\"}]${3:+,$3}}" >"$work/$1.json"; }

# Runs the manifest $1 with the input $2 and the functions $3... in this SDK.
sdk() { "$work/acceptance" "$work/$1.json" "${@:2}" >"$work/sdk" 2>"$work/err" || { cat "$work/err" >&2; fail "$1 did not run"; }; }

# The same in libextism.
reference() { LD_LIBRARY_PATH="$libextism" DYLD_LIBRARY_PATH="$libextism" "$work/reference" "$work/$1.json" "${@:2}" >"$work/other" 2>"$work/err" || { cat "$work/err" >&2; fail "$1 did not run in libextism"; }; }

# The lines must be $2.
expect() {
  [ "$(cat "$work/sdk")" = "$2" ] || { diff <(echo "$2") "$work/sdk" >&2 || true; fail "$1"; }
}

# Runs a case that must give the same lines in both, with $1 as its name.
same() {
  sdk "${@:2}"
  [ -n "$libextism" ] || return 0
  reference "${@:2}"
  diff "$work/other" "$work/sdk" >&2 || fail "$1: different from libextism"
  echo "ok: $1"
}

# As `same`, but the messages of errors can be different.
alike() {
  sdk "${@:2}"
  [ -n "$libextism" ] || return 0
  reference "${@:2}"
  diff <(kinds "$work/other") <(kinds "$work/sdk") >&2 || fail "$1: different from libextism"
  echo "ok: $1"
}
kinds() { grep -E '^(ok|error)' "$1" | sed 's/^error.*/error/'; }

# Only the WASI fixture has access to these temporary folders.
tr -d '\r' <core/wasi_tests.blood | awk '/^priv const WASI:/ { on = 1; sub(/.*r#"/, "") } on { end = sub(/"#$/, ""); print; if (end) exit }' \
  >"$work/wasi.wasm"
manifest wasi wasi
same "WASI Preview 1" wasi '' --wasi empty _start _start
expect "WASI Preview 1" $'ok \nok \nok '
alike "WASI nonzero exit and next call" wasi '' --wasi fail empty
[ "$(kinds "$work/sdk")" = $'error\nok ' ] || fail "WASI exit"
mkdir "$work/readonly" "$work/writable"
printf A >"$work/readonly/a.txt"
manifest wasi-read wasi "\"allowed_paths\":{\"ro:$work/readonly\":\"/d\"}"
alike "WASI read-only folder" wasi-read '' --wasi read mkdir read
[ "$(kinds "$work/sdk")" = $'ok \nerror\nok ' ] && [ ! -d "$work/readonly/new" ] || fail "WASI read-only folder"
manifest wasi-write wasi "\"allowed_paths\":{\"$work/writable\":\"/d\"}"
sdk wasi-write '' --wasi mkdir
expect "WASI writable folder" 'ok '
rmdir "$work/writable/new" || fail "WASI did not create the folder"
if [ -n "$libextism" ]; then
  reference wasi-write '' --wasi mkdir
  diff "$work/other" "$work/sdk" && [ -d "$work/writable/new" ] || fail "WASI writable folder in libextism"
fi

# Rust PDK: the configuration selects the vowels and a variable keeps the running total.
manifest rust count_vowels '"config":{"vowels":"o"}'
first='ok {"count":2,"total":2,"vowels":"o"}'
second='ok {"count":2,"total":4,"vowels":"o"}'
same "Rust, config and variables" rust 'Hello, World!' count_vowels count_vowels
expect "Rust, config and variables" "$first"$'\n'"$second"
sdk rust 'Hello, World!' --pool count_vowels count_vowels
expect "Rust, pool resets variables and keeps config" "$first"$'\n'"$first"

# C PDK: pass an input slice back to the host, then test recovery after an error.
manifest c-guest c_guest
same "C, input slice" c-guest '[Hello, World!]' unwrap
expect "C, input slice" 'ok Hello, World!'
same "C, error and next call" c-guest 'Hello, World!' unwrap wrap
expect "C, error and next call" $'error expected brackets\nok [Hello, World!]'
same "C, empty input" c-guest '' wrap
expect "C, empty input" 'ok []'

manifest greet greet
same "greet" greet '{"name":"Ada"}' greet greet
expect "greet" $'ok {"greeting":"Hello, Ada!"}\nok {"greeting":"Hello, Ada!"}'
same "greet, wrong input" greet '{}' greet greet
manifest greet-config greet '"config":{"greeting":"Good morning"}'
same "greet, config" greet-config '{"name":"Ada"}' greet greet
expect "greet, config" $'ok {"greeting":"Good morning, Ada!"}\nok {"greeting":"Good morning, Ada!"}'

manifest count count
same "count" count '' count count count
expect "count" $'ok 1\nok 2\nok 3'
manifest count-off count '"memory":{"max_var_bytes":0}'
alike "count, no variables" count-off '' count count

manifest loud loud
same "loud" loud 'hello' loud loud
expect "loud" $'ok HELLO!\nok HELLO!'

manifest relay relay "\"allowed_hosts\":[\"127.0.0.1\"],\"config\":{\"url\":\"$url/echo\"}"
same "relay" relay 'hello' relay relay
expect "relay" $'ok hello\nok hello'
manifest relay-404 relay "\"allowed_hosts\":[\"127.0.0.1\"],\"config\":{\"url\":\"$url/missing\"}"
same "relay, 404" relay-404 'hello' relay relay
manifest relay-large relay "\"allowed_hosts\":[\"127.0.0.1\"],\"config\":{\"url\":\"$url/echo\"},\"memory\":{\"max_http_response_bytes\":4}"
alike "relay, large body" relay-large 'hello' relay relay
manifest relay-other relay "\"allowed_hosts\":[\"*.test\"],\"config\":{\"url\":\"$url/echo\"}"
alike "relay, other host" relay-other 'hello' relay relay
grep -q "HttpNotAllowed" "$work/sdk" || fail "relay, other host: a different error"
manifest relay-none relay "\"config\":{\"url\":\"$url/echo\"}"
alike "relay, no hosts" relay-none 'hello' relay

manifest edge edge '"timeout_ms":300'
alike "edge" edge 'hi' echo quiet code7 says nope takes deep echo spin echo
expect_kinds=$'ok hi\nok hi\nerror\nerror\nerror\nerror\nerror\nok hi\nerror\nok hi'
[ "$(kinds "$work/sdk")" = "$expect_kinds" ] || fail "edge: a different result"

# Intended: after a trap this SDK starts a new instance, and libextism keeps the damaged one.
sdk edge '' dirty count
grep -q 'returned the code 1$' "$work/sdk" || { cat "$work/sdk" >&2; fail "edge: the instance after a trap is not new"; }
echo "ok: edge, new instance after a trap"

# The certificate of this server has no known signer.
if "$python" -c 'import ssl, sys; sys.exit(not ssl.HAS_TLSv1_3)'; then
  openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 1 -subj "/CN=127.0.0.1" \
    -addext "subjectAltName=IP:127.0.0.1" -keyout "$work/key.pem" -out "$work/cert.pem" 2>/dev/null
  serve https_port "$work/cert.pem" "$work/key.pem"
  manifest relay-tls relay "\"allowed_hosts\":[\"127.0.0.1\"],\"config\":{\"url\":\"https://127.0.0.1:$https_port/echo\"}"
  sdk relay-tls 'hello' relay
  grep -q '^error .*TlsErrorKind.BadCert' "$work/sdk" || { cat "$work/sdk" >&2; fail "relay, unknown certificate: a different error"; }
  echo "ok: relay, unknown certificate"
else
  need "a Python with TLS 1.3 (PYTHON)"
fi

# --- The Extism CLI ---

if command -v "$extism" >/dev/null; then
  # Runs the manifest $1 with the function $2 and the input $3, and compares the output.
  cli() {
    "$extism" call --manifest "$work/$1.json" "$2" --input "$3" "${@:4}" 2>/dev/null | tr -d '\r' >"$work/other" || fail "$1 did not run in the CLI"
    sdk "$1" "$3" "$2"
    [ "ok $(cat "$work/other")" = "$(cat "$work/sdk")" ] || fail "$1: different from the CLI"
    echo "ok: $1, Extism CLI"
  }
  cli rust count_vowels 'Hello, World!'
  cli c-guest unwrap '[Hello, World!]'
  cli greet greet '{"name":"Ada"}'
  cli greet-config greet '{"name":"Ada"}'
  cli count count ''
  cli relay relay 'hello' --enable-http-response-headers
else
  need "the Extism CLI (EXTISM)"
fi

# --- The example programs ---

[ "$("$work/greet" "$work/greet.wasm" Ada | tr -d '\r')" = 'Good morning, Ada!' ] || fail "the program greet"
[ "$("$work/loud" "$work/loud.wasm" hello | tr -d '\r')" = 'HELLO!' ] || fail "the program loud"
[ "$("$work/relay" "$work/relay.wasm" hello "$url/echo" | tr -d '\r')" = 'hello' ] || fail "the program relay"
echo "ok: the example programs"
