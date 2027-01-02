# Roadmap

The [latest release](https://github.com/Eleven19/extism-blood-sdk/releases/latest) lists what you can install.
The [milestones](https://github.com/Eleven19/extism-blood-sdk/milestones) show the work for each release.
These are targets. Test results and feedback from host applications can change the order.

## v0.9.0 — Inspect a plug-in before it runs

[v0.9.0](https://github.com/Eleven19/extism-blood-sdk/releases/tag/v0.9.0) is available.

- [Choose a cache directory](https://eleven19.github.io/extism-blood-sdk/tasks/#give-the-host-a-directory) without writing a TOML file.
- [Inspect a plug-in](https://eleven19.github.io/extism-blood-sdk/inspection/) and its dependencies without running guest code.
  Check for missing functions, incompatible signatures and WASI requirements.

[Completed work for v0.9.0](https://github.com/Eleven19/extism-blood-sdk/milestone/1)

## v0.10.0 — Measure startup and throughput

[v0.10.0](https://github.com/Eleven19/extism-blood-sdk/releases/tag/v0.10.0) is available.

- The SDK uses fewer temporary buffers for plug-in calls.
- [Compare native measurements](https://eleven19.github.io/extism-blood-sdk/performance/) for startup,
  concurrent requests, metrics and tracing on all three supported platforms.
- Run `python3 benchmarks/compare.py` with two reports to check for performance changes.

[Completed work for v0.10.0](https://github.com/Eleven19/extism-blood-sdk/milestone/2)

## v0.11.0 — Test reliability and resource limits

[v0.11.0](https://github.com/Eleven19/extism-blood-sdk/releases/tag/v0.11.0) is available.

- Stress-tested repeated loads, traps, stack overflows, timeouts, fuel exhaustion, concurrent cancellations,
  resets and pool reuse under Linux and macOS sanitizers.
- Added configurable Wasm stack limits via `EngineConfig.max_wasm_stack_bytes`, documented the Wasmtime C API
  bounds for [linked-module memory](https://eleven19.github.io/extism-blood-sdk/limits/#limit-the-number-of-resources-and-linked-module-memory),
  and added failure recovery guidance.
- Added the CLI, TUI and [browser plug-in inspector](https://eleven19.github.io/extism-blood-sdk/inspector/)
  with standalone offline HTML reports.

[Completed work for v0.11.0](https://github.com/Eleven19/extism-blood-sdk/milestone/3)

## v0.12.0 — Test more plug-in languages

[v0.12.0](https://github.com/Eleven19/extism-blood-sdk/releases/tag/v0.12.0) is available.

- Expanded Blood, Rust and C conformance tests against `libextism` 1.42.0 and Extism CLI 1.6.2.
- Added reproducible pinned fixtures for Go (`wasip1`), AssemblyScript, JavaScript (`extism-js`),
  Python (`extism-py`, Linux and macOS) and Haskell reactor startup (`_initialize` then `hs_init(0, 0)`).
- Published the [plug-in languages compatibility table](https://eleven19.github.io/extism-blood-sdk/languages/)
  with pinned PDK versions, WASI requirements and known differences.

[Completed work for v0.12.0](https://github.com/Eleven19/extism-blood-sdk/milestone/4)

## v0.13.0 — Build an extension host

[v0.13.0](https://github.com/Eleven19/extism-blood-sdk/releases/tag/v0.13.0) is available.

- Added the optional `extism.extensions` package (`extensions/host`) for directory discovery with JSON, TOML and
  YAML sidecars, contract version negotiation, SemVer dependency resolution, typed JSON calls and safe concurrent
  replacement with in-flight draining.
- Added the Morphir-inspired `ext_host` CLI example (`examples/ext_host`) and the
  [extension host guide](https://eleven19.github.io/extism-blood-sdk/extension-host/).

[Completed work for v0.13.0](https://github.com/Eleven19/extism-blood-sdk/milestone/5)

## v1.0.0 — Define a stable public API

Review the public types, functions and native interface. Publish an upgrade guide, a deprecation policy,
the supported Blood and Wasmtime versions, deployment guidance and the test results for each platform.

Release v1.0 only when the project can maintain the stated compatibility policy as Blood changes.
Verify that an application can upgrade both `extism` and `extism.http` using the published instructions.

[Track v1.0.0](https://github.com/Eleven19/extism-blood-sdk/milestone/6)

## Beyond v1.0

Investigate native Linux and Windows ARM64 builds, process isolation and an optional OpenTelemetry adapter first.
Other candidates include WASI Preview 2, the Component Model, streaming, remote registries,
signature verification and declarative host functions. These investigations have no release date.

[See the longer-term backlog](https://github.com/Eleven19/extism-blood-sdk/milestone/7)

## For every release

Update the API reference, illustrated guides and runnable examples with the code.
Test the installation steps and record changes in the [changelog](https://github.com/Eleven19/extism-blood-sdk/blob/main/CHANGELOG.md).
