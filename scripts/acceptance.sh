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

# Haskell reactor initialization: _initialize must run first, then hs_init(0, 0) once.
manifest haskell haskell_reactor
same "Haskell reactor initialization" haskell '' --wasi ready ready
expect "Haskell reactor initialization" $'ok ready\nok ready'

# Rust PDK: config, variables, pool reset, host functions, HTTP and WASI files.
manifest rust count_vowels '"config":{"vowels":"o"}'
first='ok {"count":2,"total":2,"vowels":"o"}'
second='ok {"count":2,"total":4,"vowels":"o"}'
same "Rust, config and variables" rust 'Hello, World!' count_vowels count_vowels
expect "Rust, config and variables" "$first"$'\n'"$second"
sdk rust 'Hello, World!' --pool count_vowels count_vowels
expect "Rust, pool resets variables and keeps config" "$first"$'\n'"$first"

manifest rust-greet rust_greet
same "Rust, greet" rust-greet 'Ada' greet greet
expect "Rust, greet" $'ok Hello, Ada!\nok Hello, Ada!'

manifest rust-reflect rust_reflect
same "Rust, host function" rust-reflect 'hello' reflect reflect
expect "Rust, host function" $'ok hello\nok hello'

manifest rust-http rust_http "\"allowed_hosts\":[\"127.0.0.1\"]"
same "Rust, HTTP GET" rust-http "{\"url\":\"$url/hello\",\"method\":\"GET\"}" http_get
expect "Rust, HTTP GET" 'ok hello from server'
same "Rust, HTTP POST" rust-http "{\"url\":\"$url/echo\",\"method\":\"POST\",\"data\":\"hello\"}" http_post
expect "Rust, HTTP POST" 'ok hello'
manifest rust-http-none rust_http
alike "Rust, HTTP blocked" rust-http-none "{\"url\":\"$url/hello\",\"method\":\"GET\"}" http_get
grep -q "HttpNotAllowed" "$work/sdk" || fail "Rust, HTTP blocked: a different error"

mkdir "$work/rust-rw" "$work/rust-ro"
printf hi >"$work/rust-rw/note.txt"
printf hi >"$work/rust-ro/note.txt"
manifest rust-rw rust_read_write "\"allowed_paths\":{\"$work/rust-rw\":\"/data\"},\"config\":{\"path\":\"/data/note.txt\"}"
sdk rust-rw '!' --wasi try_read try_write try_read
expect "Rust, WASI read and write" $'ok hi\nok hi!\nok hi!'
if [ -n "$libextism" ]; then
  printf hi >"$work/rust-rw/note.txt"
  reference rust-rw '!' --wasi try_read try_write try_read
  diff "$work/other" "$work/sdk" >&2 || fail "Rust, WASI read and write: different from libextism"
  echo "ok: Rust, WASI read and write"
fi
manifest rust-ro rust_read_write "\"allowed_paths\":{\"ro:$work/rust-ro\":\"/data\"},\"config\":{\"path\":\"/data/note.txt\"}"
alike "Rust, WASI read-only" rust-ro '!' --wasi try_read try_write try_read
[ "$(kinds "$work/sdk")" = $'ok hi\nerror\nok hi' ] || fail "Rust, WASI read-only"
manifest rust-rw-noconfig rust_read_write
same "Rust, WASI missing config error" rust-rw-noconfig '' --wasi try_read
expect "Rust, WASI missing config error" 'error Path not found in config'

# C PDK: input slices, config, variables, pool reset, host functions and errors.
manifest c-guest c_guest
same "C, input slice" c-guest '[Hello, World!]' unwrap
expect "C, input slice" 'ok Hello, World!'
same "C, error and next call" c-guest 'Hello, World!' unwrap wrap
expect "C, error and next call" $'error expected brackets\nok [Hello, World!]'
same "C, empty input" c-guest '' wrap
expect "C, empty input" 'ok []'
manifest c-vars c_guest '"config":{"prefix":"call="}'
same "C, config and variables" c-vars '' count_calls count_calls
expect "C, config and variables" $'ok call=1\nok call=2'
sdk c-vars '' --pool count_calls count_calls
expect "C, pool resets variables and keeps config" $'ok call=1\nok call=1'
manifest c-host c_host_guest
same "C, host function" c-host 'hello' loud loud
expect "C, host function" $'ok HELLO!\nok HELLO!'

# Go PDK (standard Go wasip1 reactor): config, variables, host functions and errors.
if [ -f "$work/go_guest.wasm" ]; then
  manifest go-guest go_guest '"config":{"vowels":"o"}'
  same "Go, config and variables" go-guest 'Hello, World!' --wasi count_vowels count_vowels
  expect "Go, config and variables" "$first"$'\n'"$second"
  sdk go-guest 'Hello, World!' --wasi count_vowels
  expect "Go, single call" "$first"
  same "Go, error" go-guest '' --wasi fail_empty
  expect "Go, error" 'error input is empty'
  same "Go, non-empty" go-guest 'hi' --wasi fail_empty
  expect "Go, non-empty" 'ok hi'
  manifest go-host go_host_guest
  same "Go, host function" go-host 'hello' --wasi loud loud
  expect "Go, host function" $'ok HELLO!\nok HELLO!'
fi

# AssemblyScript PDK: config, variables and errors (no WASI required).
if [ -f "$work/as_guest.wasm" ]; then
  manifest as-guest as_guest '"config":{"vowels":"o"}'
  same "AssemblyScript, config and variables" as-guest 'Hello, World!' count_vowels count_vowels
  expect "AssemblyScript, config and variables" "$first"$'\n'"$second"
  same "AssemblyScript, error" as-guest '' fail_empty
  expect "AssemblyScript, error" 'error input is empty'
  same "AssemblyScript, non-empty" as-guest 'hi' fail_empty
  expect "AssemblyScript, non-empty" 'ok hi'
fi

# JavaScript PDK (extism-js): config, variables, host functions and errors (WASI required).
if [ -f "$work/js_guest.wasm" ]; then
  manifest js-guest js_guest '"config":{"vowels":"o"}'
  same "JavaScript, config and variables" js-guest 'Hello, World!' --wasi count_vowels count_vowels
  expect "JavaScript, config and variables" "$first"$'\n'"$second"
  alike "JavaScript, error" js-guest '' --wasi fail_empty
  grep -q "input is empty" "$work/sdk" || fail "JavaScript, error: missing message"
  same "JavaScript, non-empty" js-guest 'hi' --wasi fail_empty
  expect "JavaScript, non-empty" 'ok hi'
  manifest js-host js_host_guest
  same "JavaScript, host function" js-host 'hello' --wasi loud loud
  expect "JavaScript, host function" $'ok HELLO!\nok HELLO!'
fi

# Python PDK (extism-py): config, variables and errors (WASI required; Linux and macOS).
if [ -f "$work/py_guest.wasm" ]; then
  manifest py-guest py_guest '"config":{"vowels":"o"}'
  same "Python, config and variables" py-guest 'Hello, World!' --wasi count_vowels count_vowels
  expect "Python, config and variables" "$first"$'\n'"$second"
  alike "Python, error" py-guest '' --wasi fail_empty
  grep -q "input is empty" "$work/sdk" || fail "Python, error: missing message"
  same "Python, non-empty" py-guest 'hi' --wasi fail_empty
  expect "Python, non-empty" 'ok hi'
fi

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
    local sdk_args=("$1" "$3")
    for flag in "${@:4}"; do
      [ "$flag" = "--wasi" ] && sdk_args+=(--wasi)
    done
    sdk_args+=("$2")
    "$extism" call --manifest "$work/$1.json" "$2" --input "$3" "${@:4}" 2>/dev/null | tr -d '\r' >"$work/other" || fail "$1 did not run in the CLI"
    sdk "${sdk_args[@]}"
    [ "ok $(cat "$work/other")" = "$(cat "$work/sdk")" ] || { diff <(echo "ok $(cat "$work/other")") "$work/sdk" >&2 || true; fail "$1: different from the CLI"; }
    echo "ok: $1, Extism CLI"
  }
  cli rust count_vowels 'Hello, World!'
  cli rust-greet greet 'Ada'
  cli rust-http http_get "{\"url\":\"$url/hello\",\"method\":\"GET\"}"
  cli rust-rw try_read '' --wasi
  cli c-guest unwrap '[Hello, World!]'
  cli c-vars count_calls ''
  cli greet greet '{"name":"Ada"}'
  cli greet-config greet '{"name":"Ada"}'
  cli count count ''
  cli relay relay 'hello' --enable-http-response-headers
  if [ -f "$work/go_guest.wasm" ]; then cli go-guest count_vowels 'Hello, World!' --wasi; fi
  if [ -f "$work/as_guest.wasm" ]; then cli as-guest count_vowels 'Hello, World!'; fi
  if [ -f "$work/js_guest.wasm" ]; then cli js-guest count_vowels 'Hello, World!' --wasi; fi
  if [ -f "$work/py_guest.wasm" ]; then cli py-guest count_vowels 'Hello, World!' --wasi; fi
else
  need "the Extism CLI (EXTISM)"
fi

# --- The example programs ---

[ "$("$work/greet" "$work/greet.wasm" Ada | tr -d '\r')" = 'Good morning, Ada!' ] || fail "the program greet"
[ "$("$work/loud" "$work/loud.wasm" hello | tr -d '\r')" = 'HELLO!' ] || fail "the program loud"
[ "$("$work/relay" "$work/relay.wasm" hello "$url/echo" | tr -d '\r')" = 'hello' ] || fail "the program relay"
echo "ok: the example programs"
