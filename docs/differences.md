# Differences from the Rust SDK

This page compares the source of this SDK with Extism 1.42.0. The features below are new since version 0.1.0.

## Runtime features

| Feature | How to use it in Blood |
| --- | --- |
| [WASI Preview 1](manifest.md#wasi) | Use `with_wasi()`. A host path with `ro:` gives read access only |
| [Linked modules](manifest.md#more-than-one-module) | Name each dependency. The main module exports the functions for the host |
| [Module downloads](manifest.md#download-a-module) | Use `from_json_with_http` with a separate list of permitted servers |
| [Cancellation](tasks.md#stop-a-call) | Lend a cancellation token to another task |
| [Fuel](limits.md#fuel) | Set a budget for each call and optionally another for initialization |
| [Compiled modules](tasks.md#what-a-plug-in-costs) | Use `CompiledPlugin.instantiate` for each independent instance |
| Haskell initialization | The SDK calls `hs_init(0, 0)` after `_initialize` if the reactor exports both |

## Different on purpose

| | Rust SDK | This SDK |
| --- | --- | --- |
| After a trap | The next call uses the same instance | The next call starts a new instance |
| `max_pages` | One limit for all memories together. The plug-in stops at the limit | A limit for each memory (via Wasmtime C API `wasmtime_store_limiter`). Pair with `EngineConfig.max_memories` to bound linked modules; `memory.grow` gives -1, as Wasm says |
| Stack limit | Fixed by Wasmtime defaults | Configurable per engine via `EngineConfig.max_wasm_stack_bytes` (64 KiB to 14 MiB; default 8 MiB) |
| `max_pages` and tables | No limit | The same limit, in bytes |
| HTTP | On | Off, until the program has [an HTTP client](http.md) |
| HTTP redirects | It follows them, and does not check the new host | It does not follow them. The plug-in gets the status |
| TLS | 1.2 and 1.3 | 1.3 |
| Private addresses | Allowed, if the host is allowed | Only with `extism.http.Unrestricted` |
| Patterns in `allowed_hosts` | `*`, `?`, and sets such as `[12]`. Large and small letters are different | `*` and `?`. Large and small letters are the same |
| HTTP method `TRACE`, and a user name in the URL | Allowed | Refused |
| Headers `Host`, `Content-Length`, `Transfer-Encoding` | The plug-in can set them | They must fit the request, or the request fails. `Transfer-Encoding` always fails |
| Size of a variable that is replaced | The old and the new value count for a moment | Only the new value counts |
| Host functions | Rust functions, with user data | One closure for each call |
| Log | The `tracing` crate | The service `std.Log` |

## The same

A test (`scripts/acceptance.sh`) compares these with `libextism` 1.42.0 (the Rust SDK) and, where applicable, the Extism CLI 1.6.2. See [Plug-in languages](languages.md) for the full compatibility table.

- The input, the output, and the error message across Blood, Rust, C, Go, AssemblyScript, JavaScript and Python plug-ins.
- Rust plug-ins covering config and variables (`count_vowels`), greetings (`greet`), custom host functions (`reflect`), HTTP GET/POST/blocked requests (`http`), and WASI file reads, writes, read-only paths and missing config errors (`read_write`).
- C plug-ins covering input slices, empty input, config, variables, pool resets, custom host functions (`shout`) and recovery after an error.
- Go (`wasip1`), AssemblyScript, JavaScript (`extism-js`) and Python (`extism-py`) plug-ins covering config, variables, errors and (for Go and JavaScript) custom host functions.
- Haskell reactor initialization (`_initialize` followed once by `hs_init(0, 0)`).
- The config and the variables from call to call, and what occurs without variables.
- HTTP requests to an allowed server, an answer 404, a body that is too large, and a server that is not allowed.
- A trap, a time limit, and a function that is not there.
- A WASI guest with no arguments, environment or folders, repeated commands, a nonzero exit and the next call.
- Reading from a read-only WASI folder and creating a directory with and without permission.

These also follow Extism:

- An empty value in the config or in a variable is no value.
- A plug-in gets the headers of an HTTP answer only if the host permits it.
- A field in the manifest that nobody knows is an error.
