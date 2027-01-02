# Changelog

This file follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [0.13.0] - 2027-01-02

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Optional `extism.extensions` package (`extensions/host`) with directory discovery (`discover_dir`) supporting
  JSON (`.config.json`), TOML (`.config.toml`) and YAML (`.config.yaml` / `.config.yml`) sidecars, contract
  version negotiation (`ContractRange`), `SemVer` dependency checks, topological registration (`Registry`),
  typed JSON calls (`SlotToken.call_json`), and safe concurrent live replacement (`ExtensionSlot` /
  `Registry.replace`) that drains active calls while routing new calls to the replacement.
- Morphir-inspired CLI example (`examples/ext_host`) with `list`, `run` and `replace` subcommands, plus
  `examples/ext_host/check.py` in CI.
- Extension host guide in `docs/extension-host.md` and on the documentation site at `/extension-host/`.

## [0.12.0] - 2027-01-02

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Expanded Rust (`extism/plugins` v1.1.1) and C (`c-pdk` v1.1.0) conformance tests in `scripts/acceptance.sh`
  covering greetings, config, variables, pool reset, host functions (`shout`, `host_reflect`), HTTP requests
  and WASI file access against `libextism` 1.42.0 and Extism CLI 1.6.2.
- Reproducible pinned guest fixtures for Go (`go-pdk` v1.1.3, standard Go `wasip1`), AssemblyScript
  (`@extism/as-pdk` 1.0.0), JavaScript (`extism-js` v1.7.0), Python (`extism-py` v0.1.5 on Linux x86-64 and
  macOS arm64) and Haskell reactor startup (`_initialize` followed once by `hs_init(0, 0)`).
- Published the plug-in language compatibility table in `docs/languages.md` and on the documentation site at
  `/languages/`.

## [0.11.0] - 2027-01-02

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Set `EngineConfig.max_wasm_stack_bytes` (64 KiB to 14 MiB; default 8 MiB) to configure the Wasm stack limit
  per engine and recover cleanly after stack overflow traps.
- Stress tests for concurrent `CompiledPlugin` instantiate/close lifecycles, repeated trap/stack-overflow/fuel/reset
  recovery, concurrent `PluginPool` cancellation and worker reuse, multi-result host callback aborts, and WASI capture resets.
- Optional plug-in inspector CLI and TUI (`blood run inspector.main -- inspect FILE [--tui] [--json] [--html FILE]`)
  with standalone offline HTML reports and a local browser inspector at `/inspector/`.
- Documented the pinned Wasmtime C API evaluation for linked-module memory limits and added a runtime failure
  diagnosis table in `docs/limits.md` and `docs/troubleshooting.md`.

### Changed

- Hardened cleanup in `core/shim.c` for unconsumed host callback results on close, captured WASI buffers on reset,
  and linked module duplication.
- Simplified the documentation site front page and top navigation bar with focused path cards and a searchable
  directory.

## [0.10.0] - 2027-01-01

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Run `python3 benchmarks/run.py` to compare startup with empty and warm caches, concurrent pool requests
  and the cost of monitoring. The report includes allocation counts for byte, text and JSON calls.
- Compare two reports with `python3 benchmarks/compare.py`. CI saves a native report for each platform
  and warns when a measurement exceeds the baseline limit.

### Changed

- Borrow function names and text and JSON input bytes during a call. Reuse the output buffer for valid UTF-8 text.

## [0.9.0] - 2027-01-01

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Use `CompilationCache.Directory { path }` to keep compiled code in a host directory without supplying a TOML file.
  The SDK creates missing folders and reserves the `extism-wasmtime` subdirectory for compiled code.
  If it cannot create or write the directory, the open fails with `LoadError.Invalid`.
- List imported functions with `imported_functions()` on a compiled or open plug-in. Use
  `CompiledPlugin.check_compatibility` to check host declarations without running guest code.
- Inspect a local Wasm binary or text file with `blood run programs.inspect.main -- FILE`.

## [0.8.0] - 2027-01-01

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Use `PoolToken.wait_with` to wait for an idle plug-in with a time limit. Cancelling the task scope stops the wait.
- Read worker occupancy, waiting requests, acquisitions, immediate refusals, timeouts and cancellations with
  `PluginPool.stats()` or `PoolToken.stats()`.
- Set `EngineConfig.observability` to `.Metrics` to read call totals and the last outcome for each plug-in.
  Use `.Trace` to also send spans and structured events to `std.Log`. Both options exclude guest data and error messages.

## [0.7.0] - 2027-01-01

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Inspect the functions of the main module with `exported_functions()` and check a signature with
  `can_call(name)` before any guest code runs.
- Read the plug-in ID and the remaining call time in a host function.
- Change, remove or restore configuration settings between calls. A pool restores the original settings
  when each request ends.
- Set limits on the number of Wasm instances, memories and tables in each store with `EngineConfig`.

## [0.6.0] - 2027-01-01

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- Hosts can enable Wasmtime's disk cache, select an optimization level and control parallel compilation.
  Pass an optional `EngineConfig` to `Plugin.open` or `CompiledPlugin.new`. The disk cache is off by default.
- Hosts can profile a call and inspect a Wasm stack trace with
  `Plugin.last_profile` and `Plugin.last_trace`. They can also enable native debug information.
  Each option is off by default.

## [0.5.0] - 2027-01-01

This release is for Blood 0.0.30 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- A host function can return up to 16 values. Use `HostFn.more_results` and `Plugin.call_with_results`.
- Tests compare Rust and C plug-ins in the Blood SDK, libextism and the Extism CLI.

### Changed

- The SDK, examples and documentation site now use Blood 0.0.30.

### Fixed

- The marketplace example finds its plug-ins when the path to the plan uses Windows backslashes.

## [0.4.0] - 2027-01-01

This release is for Blood 0.0.28 on Linux x86-64, macOS arm64 and Windows x86-64.
If you use both packages, update `extism` and `extism.http` together.

### Added

- A fixed-size plug-in pool. Each request gets an idle plug-in or a `PoolError.Busy` error. The pool resets
  the guest when the request ends, even after a failed call.
- `Plugin.last_call()` reports the plug-in ID, elapsed time, fuel use and size of the main memory export.
- A benchmark for opening a plug-in, reusing compiled code, using a pool and keeping one guest open.

## [0.3.0] - 2026-12-31

This release is for Blood 0.0.28 on Linux x86-64, macOS arm64 and Windows x86-64.
WASI stays off by default. If you use both packages, update `extism` and `extism.http` together.

### Added

- The host can supply WASI arguments, environment variables and standard input. It can capture up to 1 MiB per output
  stream per call by default, set another limit and check whether the SDK discarded bytes.
- A WASI reactor example and guide. The host boards two passengers and resets the guest.
- `Plugin.reset`, `Plugin.id` and `Plugin.has_wasi` for control and identification of open plug-ins.

## [0.2.0] - 2026-12-31

This release is for Blood 0.0.28 on Linux x86-64, macOS arm64 and Windows x86-64.

### Added

- An illustrated guide to WASI Preview 1 with a Blood host and guest, and file access checks in CI.
- Opt-in WASI Preview 1 with read-only or writable folders, guest exit codes and Haskell initialization.
- Linked modules, SHA-256 checks for dependencies and module downloads from hosts that the program permits.
- Separate fuel budgets for initialization and calls, fuel use, cancellation from a task and reusable compiled modules.
- An example application, `examples/market`: a marketplace of rental, inventory and payment plug-ins that use each other
  through the host. All payments are simulations.
- A small example, `examples/hello`, with a plug-in and its host in one workspace.
- Eleven guides in the new section "Build an application", from a plug-in and its host to a comparison with the Component Model.
- 30 SVG pictures across 21 guides, built from a shared cast in `docs/pictures/cast.svg` and checked by the site build.
- `llms.txt` and a Markdown version of each page (`SLUG/index.html.md`) with included code and picture descriptions for AI agents.
- Support for Windows x86-64, using Win32 threads in `core/shim.c` and the official Wasmtime 48.0.12 archive.
- Light, dark, and system theme toggles in the top bar of the documentation site.

## [0.1.0] - 2026-12-31

This is the first release. It is for Blood 0.0.28, on Linux x86-64 and macOS arm64.

### Added

- Package `extism`: load a plug-in, and call it with bytes, text or JSON.
- Manifests in Blood and in Extism's JSON form, with config, variables, a hash, and limits for time and memory.
- Host functions as closures, which can use services and fail with an error type of your own.
- The log messages of plug-ins, through `std.Log`.
- Package `extism.http`: HTTP requests of plug-ins, with Blood's HTTP client or a client of your own. It is off until a
  program provides it.
- Three examples, and a documentation site.
