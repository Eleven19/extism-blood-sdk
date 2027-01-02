# Plug-in languages

An Extism plug-in is a WebAssembly module that follows the Extism ABI.
This SDK runs plug-ins written in many languages and tests them against
`libextism` 1.42.0 (Wasmtime) and the Extism CLI 1.6.2 (wazero).

## Compatibility matrix

`scripts/acceptance.sh` builds or downloads pinned fixtures for each language below and compares the output with other Extism hosts.

| Language | Pinned PDK and toolchain | WASI required | Tested features | Compared with | Status |
| --- | --- | --- | --- | --- | --- |
| Blood | `extism-blood-pdk` (`d833f53`), Blood 0.0.30 | No (optional) | JSON, config, variables, host functions, HTTP, traps, timeouts, WASI command and reactor | `libextism`, Extism CLI | Supported on Linux, macOS, Windows |
| Rust | `extism/plugins` v1.1.1 (`count_vowels`, `greet`, `reflect`, `http`, `read_write`) | Only for `read_write` | Config, variables, pool reset, host functions (`host_reflect`), HTTP GET/POST/blocked, WASI read/write/read-only, errors | `libextism`, Extism CLI | Supported on Linux, macOS, Windows |
| C | `extism/c-pdk` v1.1.0 (`805e1b08`), Clang + `wasm-ld` (LLVM 22) | No | Input slices, empty input, config, variables, pool reset, host functions (`shout`), error recovery | `libextism`, Extism CLI | Supported on Linux, macOS, Windows |
| Go | `github.com/extism/go-pdk` v1.1.3, standard Go (`GOOS=wasip1 GOARCH=wasm -buildmode=c-shared`) | Yes | Config, variables, host functions (`shout`), errors | `libextism`, Extism CLI | Supported on Linux, macOS, Windows |
| AssemblyScript | `@extism/as-pdk` 1.0.0, `assemblyscript` 0.27.36 | No | Config, variables, errors | `libextism`, Extism CLI | Supported on Linux, macOS, Windows |
| JavaScript | `extism/js-pdk` (`extism-js`) v1.7.0, Binaryen `version_126` | Yes | Config, variables, host functions (`shout`), errors | `libextism`, Extism CLI | Supported on Linux, macOS, Windows |
| Python | `extism/python-pdk` (`extism-py`) v0.1.5, Binaryen `version_126` | Yes | Config, variables, JSON, errors | `libextism`, Extism CLI | Built and tested on Linux x86-64 and macOS arm64; see note below |
| Haskell | Reactor startup contract (`_initialize` then `hs_init(0, 0)`) | Yes | Reactor initialization order and repeated calls | `libextism` | Startup contract verified; GHC Wasm compiler not run in CI |

## Reproducible fixtures

All fixture sources and SHA-256 digests are in the repository. Run `scripts/acceptance.sh` to build and verify them.

- **Blood**: `greet`, `count`, `loud` and `relay` from `extism-blood-pdk` commit `d833f53`.
- **Rust**: Prebuilt `.wasm` files from `extism/plugins` v1.1.1, verified by SHA-256 in `scripts/guest_fixtures.py`.
- **C**: `scripts/c_guest.c` (slices, config, variables, errors) and `scripts/c_host_guest.c` (`shout`), compiled with `clang --target=wasm32-unknown-unknown -ffreestanding -O2` and `wasm-ld --no-entry` against pinned `extism-pdk.h`.
- **Go**: `scripts/guests/go/main.go` and `scripts/guests/go/host/main.go` pinned in `go.mod` / `go.sum`, built with standard Go 1.24+ (`GOOS=wasip1 GOARCH=wasm go build -buildmode=c-shared`). TinyGo is not required.
- **AssemblyScript**: `scripts/guests/assemblyscript/index.ts` pinned in `package.json` and `package-lock.json`, compiled with `asc --use abort=index/myAbort --optimize`.
- **JavaScript**: `scripts/guests/js/plugin.js` (`plugin.d.ts`) and `scripts/guests/js/host.js` (`host.d.ts`), compiled with SHA-256-verified `extism-js` v1.7.0 and Binaryen `version_126`.
- **Python**: `scripts/guests/python/plugin.py`, compiled on Linux x86-64 and macOS arm64 with SHA-256-verified `extism-py` v0.1.5 and Binaryen `version_126`.
- **Haskell**: `scripts/guests/haskell/reactor.wat`, a Wasm reactor that traps if `_initialize` does not run first or if `hs_init(0, 0)` does not run once immediately after `_initialize`.

## WASI requirements

Plug-ins compiled to WASI Preview 1 require `manifest.with_wasi()` (or `manifest.with_wasi_output()` when you want to capture standard output and standard error):

- **Always enable WASI** for Go (`wasip1`), JavaScript (`extism-js`), Python (`extism-py`) and Haskell reactors.
- **Optional** for Blood, Rust, C and AssemblyScript, unless the guest accesses WASI files, arguments, clocks or standard streams (such as Rust `read_write.wasm`).

See [Run a WASI command](wasi.md) and [Run a WASI reactor](wasi-streams.md) for host configuration details.

## Known differences and unsupported cases

- **Custom host functions in the Extism CLI**: `extism call` does not register custom functions in `extism:host/user`. Plug-ins that import `shout` or `host_reflect` are placed in separate fixtures and compared against `libextism` via `scripts/reference.c`.
- **Guest stack traces in error messages**: JavaScript (`extism-js`) and Python (`extism-py`) attach guest stack frames after the error message. Both hosts report a plug-in error containing the guest message.
- **Python compiler on Windows**: `extism/python-pdk` v0.1.5 publishes prebuilt `extism-py` compilers for Linux x86-64 and macOS arm64 only. `scripts/guest_fixtures.py` skips building `py_guest.wasm` on Windows with an explicit notice. A compiled Python `.wasm` module uses standard WASI Preview 1 and runs on all three host platforms.
- **Haskell cross-compiler**: CI verifies the SDK's `_initialize` and `hs_init(0, 0)` sequence against `libextism` using a Wasm reactor fixture (`scripts/guests/haskell/reactor.wat`) and unit tests, rather than installing a full GHC WebAssembly cross-toolchain.
- **WASI Preview 2 and the Component Model**: Not supported in this SDK. See [Extism and the Component Model](components.md).
- **Intentional runtime differences**: After-trap instance reset, per-memory `max_pages` bounds, TLS 1.3 and HTTP redirect rules are documented in [Differences from the Rust SDK](differences.md).
