# Roadmap

The [latest release](https://github.com/Eleven19/extism-blood-sdk/releases/latest) lists what you can install.
The [milestones](https://github.com/Eleven19/extism-blood-sdk/milestones) show the work for each release.
These are targets. Test results and feedback from host applications can change the order.

## v0.9.0 — Inspect a plug-in before it runs

The host needs to know which functions a plug-in expects and whether it can supply them.

- Choose a directory for compiled code without writing a TOML file. This change is on `main` in [#17](https://github.com/Eleven19/extism-blood-sdk/pull/17).
- List the functions that the main module and its dependencies import. Show the module, name, parameters and results.
- Report missing functions, incompatible signatures and WASI requirements together.
- Provide a command and an illustrated guide to inspect a local plug-in without running guest code.

[Track v0.9.0](https://github.com/Eleven19/extism-blood-sdk/milestone/1)

## v0.10.0 — Measure startup and throughput

Measure startup with an empty cache and a warm cache. Compare repeated calls, concurrent requests
and pool waits on each supported platform. Measure the cost of metrics and tracing.
Use a reproducible Morphir CLI example if one is available.

Publish the results and test conditions. Use them to find unnecessary copies and detect slowdowns
that exceed normal variation.

[Track v0.10.0](https://github.com/Eleven19/extism-blood-sdk/milestone/2)

## v0.11.0 — Test reliability and resource limits

Run long tests that open, cancel, reset and close plug-ins. Check for leaked memory, handles and workers.
Test recovery after traps, timeouts and cancellation during concurrent calls.

Check whether the Wasmtime C API can support a configurable stack limit and a memory budget shared by
linked modules. Document what the host can enforce and how to diagnose failures.

[Track v0.11.0](https://github.com/Eleven19/extism-blood-sdk/milestone/3)

## v0.12.0 — Test more plug-in languages

Extend the Blood, Rust and C tests. Add examples for Go or TinyGo, AssemblyScript, JavaScript and Python.
Verify Haskell initialization and execution. Compare results with the Extism CLI and libextism where possible.
Publish a compatibility table with the tested PDK versions and known differences.

[Track v0.12.0](https://github.com/Eleven19/extism-blood-sdk/milestone/4)

## v0.13.0 — Build an extension host

Build a command-line example that finds and registers plug-ins, checks versions and dependencies,
and calls typed JSON functions. Keep these helpers optional.
Show how to replace a plug-in while active calls finish. If the replacement fails validation,
the host must keep the working version.

[Track v0.13.0](https://github.com/Eleven19/extism-blood-sdk/milestone/5)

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
