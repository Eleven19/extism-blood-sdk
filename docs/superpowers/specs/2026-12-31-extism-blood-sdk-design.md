# Design: extism-blood-sdk 0.1

An Extism host SDK for Blood. A Blood program uses it to load an Extism plug-in, call its functions,
and give it config, variables, HTTP and host functions.

Damian approved the approach on 2026-12-31. This document gives the details.

## Decisions

| Subject | Decision |
|---|---|
| Runtime | Wasmtime 48.0.12 (long-term release), through its C API |
| Kernel | `extism-runtime.wasm` of Extism v1.42.0, not changed, embedded in the package |
| Host functions | The plug-in runs on a worker thread. Blood answers its calls on the thread of the caller |
| Supply of Wasmtime | `.tar.gz` archives in a release of this repository, pinned by SHA-256 |
| HTTP | Off by default. One dependency and one word turn on Blood's own HTTP client |
| Blood | 0.0.28 |
| Platforms | Linux x86-64 and macOS arm64 |

## Packages

The repository is a workspace without a root package:

| Folder | Package | Capabilities | Use |
|---|---|---|---|
| `core` | `extism` | none | The SDK |
| `http` | `extism.http` | `.Clock .Fs .Net .Process .Random .Scheduler` | HTTP for plug-ins, on Blood's client |
| `examples/*` | | | Programs that show the SDK. The acceptance test uses them |

There are two packages because Blood's `http` package needs six capabilities. A program without HTTP
does not download it and does not grant them. The root of the workspace cannot be the package
`extism`: Blood limits the grants of a workspace to the capabilities of its root package.

The package `extism` needs one capability, `Fs`, to read the files of plug-ins. Blood gives a fetched package no access to
files unless the user grants it, so the install command has `--caps Fs`.

## How a call works

One small C file, `core/shim.c`, connects Blood and Wasmtime. Each plug-in has one worker thread.
Blood and the worker take turns: only one of them runs.

1. Blood starts a call and waits.
2. The worker runs the plug-in.
3. If the plug-in calls the host, the worker copies the arguments, and Blood continues.
4. Blood answers with ordinary code. The worker writes the answer into the memory of the plug-in.
5. At the end, Blood gets the output or the failure.

Blood cannot give services or captured variables to a function that C calls. With turns, C never calls
Blood, so a host function is a normal closure. The cost is about 20 µs for each host call. A direct
C callback costs about 0.03 µs. A later version can make this faster without a change to the API.

While a plug-in runs, the call blocks one thread of a task pool.

## API

Names below are final for 0.1.

```blood
let manifest = extism.Manifest.file("loud.wasm")?
    .with_config("mark", "!")
    .with_timeout_ms(1_000)
let plugin = extism.Plugin.open(manifest, [extism.HostFn.block("shout")])?
defer extism.Plugin.close(move plugin)
let out = plugin.call_with("loud", input, { c => Voice.shout(c.text()?) })?
```

- **`Plugin`** is `linear` and every call takes it as `mut`. Blood refuses a program that does not close
  a plug-in, that calls it from its own host function, or that uses it in two tasks at a time. Two
  plug-ins can run at the same time.
- **Calls:** `call` (bytes), `call_text`, `call_json`, and `call_with` for host functions.
- **`HostFn`** gives the name, module, parameter types and result type of a host function. A plug-in that
  imports a function which is not in the list does not load. `HostFn.block(name)` has one block as
  parameter and one block as result, which is the usual form.
- **The closure** of `call_with` gets a `HostCall` and returns text, bytes, a number, `()` or a `Value`. It can
  fail with its own error type, which comes back to the caller. The caller owns no block: the shim
  copies arguments, and allocates the result. The plug-in frees the result.
- **Services:** a call needs `extism.Wasmtime`, `extism.Http` and `std.Log`. The bundle `extism.Live` gives the
  first two. The program selects the log layer, for example `std.Log.Null`.
- **Logs** of the plug-in go to `std.Log` with the target `extism`. The plug-in reads its log level from
  `std.Log.enabled`.

### Failures

`LoadError`: `Invalid` (not a module, or an import that is not known), `BadManifest`, `BadHash`, `Unsupported`.

`CallError`:

| Variant | Cause |
|---|---|
| `Plugin { message, code }` | The plug-in set an error, or returned a code that is not 0 |
| `Trap { message, trap }` | Wasm trap, for example `unreachable` or a full stack |
| `Timeout { after_ms }` | The time limit of the manifest |
| `NoFunction { name }` | The plug-in does not export the function |
| `BadSignature { name }` | The export has parameters, or a result that is not one `i32` |
| `BadReply { name }` | The answer of a host function has the wrong type, or there is no closure |
| `VarsFull { max_bytes }` | A variable does not fit in the limit |
| `HttpNotAllowed { url }` | The host is not in `allowed_hosts` |
| `Http { error }` | There is no HTTP client, or the request failed |
| `BadOutput { message }` | The output is not UTF-8 or not the expected JSON |

### After a failure

A trap, a timeout or a failure in a host function stops the plug-in in the middle of its work. The SDK
discards that instance. The next call makes a new one, and variables and config stay. `libextism`
1.42.0 continues with the old instance, whose globals can be wrong. `Plugin` failures keep the instance.

## Manifest

`Manifest.new(bytes)`, `Manifest.file(path)` and `Manifest.from_json(text)`. The JSON form is that of Extism, and
unknown fields are errors, as in the Rust SDK. A module can be a Wasm binary or the text format.

| Field | 0.1 |
|---|---|
| `wasm` | One module: `path` or `data`, with `name` and `hash`. `url` or more than one module gives `Unsupported` |
| `config`, `timeout_ms`, `allowed_hosts` | Yes |
| `memory.max_pages` | Yes, for each memory. The Rust SDK limits the total of all memories, and stops the plug-in at the limit. Here `memory.grow` gives -1, as Wasm says. A table has the same limit in bytes, which Extism does not have |
| `memory.max_var_bytes` | Yes. Default 1 MiB, and 0 disables variables. Each entry counts key, value and 48 bytes |
| `memory.max_http_response_bytes` | Yes. Default 50 MiB |
| `allowed_paths` | `Unsupported` if it is not empty, because it needs WASI |

An empty value in config or variables is the same as no value, as in Extism.

## HTTP

The core package has the service `extism.Http`, with one function, `send`. Before `send`, the core checks the
host against `allowed_hosts`. Without that list, all requests are refused. In a pattern, `*` and `?` have a
special meaning. The core sends the normalized URL that it checked, not the text of the plug-in.

### The opt-in

By default there is no client, and a request fails with a clear message. To turn on Blood's client:

1. Add the package `extism.http`. `blood pkg add` prints the four `Grant` lines that Blood requires.
2. Change one word: `provide { std.sys.Host, std.Log.Null, extism.Live }` becomes
   `provide { std.sys.Host, std.Log.Null, extism.http.Live }`.

That is the acceptance of the risk. There is no flag, prompt or warning at run time. The README and the
documentation of the package say one time that Blood's TLS is not audited.

| Layer or bundle | Use |
|---|---|
| `extism.http.Live` | HTTPS to public addresses, with `tls.Unaudited` |
| `extism.http.Unrestricted` | The same, with clear `http://` and private addresses. `allowed_hosts` still applies |
| `extism.http.Public` | The layer of `Live` without a TLS choice, for example with AWS-LC (`tls.awslc`) |
| `extism.http.FromClient` | Any `http.Client`, for example with retries or a test stub |

Users who do not want Blood's TLS code can use AWS-LC, a C library, with the same HTTP client.

The Rust SDK follows redirects and does not check their hosts. Version 0.1 does not follow them: the
plug-in gets the 3xx status. Blood's client speaks TLS 1.3 only. Response headers are off by default, as in
Extism. `Manifest.with_response_headers()` turns them on.

The time limit of the plug-in includes HTTP and host functions. HTTP gets the time that remains. A host
function that blocks is not stopped, but the plug-in stops when it returns. One Wasm instruction that
fills a very large memory is not stopped either, so a program that does not trust its plug-ins also sets `max_pages`.

## Supply of Wasmtime

Blood accepts `.tar.gz` and `.zip`. Wasmtime publishes only `.tar.xz` for Linux and macOS. The script
`scripts/repack_wasmtime.sh` downloads the official file, checks its SHA-256, and writes an archive with
`include/`, `lib/libwasmtime.a`, and `LICENSE`. The result is the same for each run, so that anybody can check it. The
archives are assets of the release `wasmtime-48.0.12-1`. Its tag is not a version of the SDK.

Each platform downloads 12 to 15 MB one time. A stripped program is about 12 MB.

## Licenses

The repository is Apache-2.0. It contains the kernel, BSD-3-Clause, copyright Dylibso, and its programs contain
Wasmtime, Apache-2.0 with the LLVM exception. `THIRD-PARTY-NOTICES.md` has both texts.

## Tests

- `blood test` with small modules in the text format, for each row of the tables above.
- `blood test` for `extism.http` with a stub client, without network.
- `scripts/acceptance.sh` runs the examples of the PDK at a fixed commit in this SDK, in `libextism` 1.42.0 and in the
  Extism CLI, and compares output and errors. Each intended difference has its own test.
- CI on Linux x86-64 and macOS arm64, with pinned downloads.

## Documentation site

As in the PDK, a Blood program in `site/` makes the documentation with Blood's `http` and `html` packages. It serves the
site, or writes it as static files for GitHub Pages. It is a project of its own, because it needs network and file access.

The guides are Markdown files in `docs/`, which GitHub also shows. Their code comes from files that the tests compile. The
API reference comes from the `///` comments of both packages. A link that goes nowhere stops the build.

The site of the PDK runs plug-ins in the page. This site does not: the SDK is a native host, and a browser cannot run it.

## Not in 0.1

WASI and `allowed_paths`, more than one module, modules from a URL, redirects, fuel, cancel from another task, compiled
plug-ins and pools, Haskell initialization (`hs_init`), a limit for the total memory, other platforms.

## What we know, and what we do not know

Probes on macOS arm64 with Wasmtime 48.0.12 ran these parts from Blood: calls, config, variables, logs, host closures with
services and typed failures, timeout, traps, a full stack, HTTP to a local server, HTTPS to a public server with
`tls.Unaudited` and with AWS-LC, and the opt-in from a separate repository.

`tls.Unaudited` refused a self-signed certificate and a certificate for a different name.

Not tested: Linux, the memory limit, and an archive that we host. The plan tests all three.
