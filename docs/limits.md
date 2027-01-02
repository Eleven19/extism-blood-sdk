# Limits

By default, a plug-in cannot read your files. You can give it access to folders with [WASI](manifest.md#wasi).
Set limits on the time and memory that a plug-in can use.

```blood docs/snippets/manifest.blood#untrusted
```

| Limit | If you do not set it | At the limit |
| --- | --- | --- |
| `with_timeout_ms` | No limit | `CallError.Timeout` |
| `with_fuel` | No limit | `CallError.OutOfFuel` |
| `with_initialization_fuel` | The call fuel limit | `CallError.OutOfFuel` |
| `with_max_pages` | No limit. A usual, 32-bit memory ends at 4 GiB | The plug-in gets no more memory |
| `with_max_var_bytes` | 1 MiB | `CallError.VarsFull` |
| `with_max_http_response_bytes` | 50 MiB | `CallError.Http` |
| [`with_wasi_capture_limit`](wasi-streams.md#read-the-two-output-streams) | Capture off, or 1 MiB per stream with `with_wasi_capture()` | Further bytes are discarded and the stream is marked as truncated |
| `with_allowed_host` | No host | `CallError.HttpNotAllowed` |

![The host calls a plug-in behind the wall in a room with a ceiling for with_max_pages and a clock for with_timeout_ms. The
plug-in runs in a circle and is stopped at the limit with Timeout.](pictures/limits.svg)

## Time

The limit is for one call. It includes the host functions and the HTTP requests of the call. A loop without end stops, and
the next call starts a [new instance](calls.md#after-a-failure) with fresh memory.

The SDK stops Wasm code between two steps. One step that fills a very large memory comes to its end first. `with_max_pages` keeps
such a step short, so set both limits.

The SDK cannot interrupt a host function or a blocking WASI operation while it runs. See [Host functions](host-functions.md#time).

## Fuel

Use `with_fuel(10_000_000)` to give each call a budget of Wasmtime fuel. The cost depends on the Wasm instructions.
The budget includes the kernel operations that prepare the input. It does not measure time spent in host functions.
Use a time limit too.

Start functions and constructors share a separate budget of the same size. To change it, add
`with_initialization_fuel` together with `with_fuel`. Zero gives no fuel. If the plug-in runs out of fuel, the
next call starts a fresh instance. Read the last call's use with `plugin.fuel_consumed()`.

## Memory

A page has 64 KiB, so 256 pages are 16 MiB. Extism has a memory of its own for input, output and variables that the plug-in
reads. It has the same limit. If the input does not fit, the call fails with `Trap`.

If a module starts with more memory than the limit, it loads, but each call fails with `Trap`.

The limit is for each memory, and not for all together. It also applies to each table. The Rust SDK is different here, see
[Differences](differences.md).

## Limit the number of resources and linked-module memory

With SDK version 0.7.0 or later, the host can set three store resource limits in [`EngineConfig`](reference.md#engineconfig).
Each open plug-in has its own Wasmtime store. The limits apply to the kernel, the main module
and all linked modules together. An unset limit uses the Wasmtime default.

| Setting | What it counts |
| --- | --- |
| `max_instances` | Wasm instances, including the Extism kernel |
| `max_memories` | Linear memories, including the kernel memory |
| `max_tables` | Wasm tables |

For example, with `max_memories: .Some(3)` and `with_max_pages(256)`, the store can have
at most three linear memories of 16 MiB each. The kernel uses one of them, leaving two for the
main module and one linked module.
Each memory still has its own limit. Free space in one does not increase the limit of another.
The 48 MiB ceiling (`max_memories × max_pages × 64 KiB`) excludes tables, compiled code and host allocations.
Each pool member has its own bound.

Why is there no single pooled byte budget shared across linked memories? The pinned Wasmtime C API
exposes only `wasmtime_store_limiter`, which sets a per-memory byte cap and a total memory count.
It does not expose a per-store custom `ResourceLimiter` callback like Wasmtime's Rust API.
Wasmtime's custom `wasmtime_memory_creator_t` runs at the engine level rather than per store and
requires replacing Wasmtime's guard-page virtual memory allocator, so this SDK keeps the safe
per-store `max_pages` and `max_memories` bounds.

If the kernel cannot fit, opening an instance fails with `LoadError.Invalid`. If a linked module
or the main module cannot fit, the first call fails with `CallError.Trap`.

## Stack

By default, each plug-in has an 8 MiB Wasm stack inside a 16 MiB worker thread stack.
Deep recursion ends with `CallError.Trap` (trap code `0`), and the next call starts a fresh instance.

To tighten or raise the stack limit, set `max_wasm_stack_bytes` in [`EngineConfig`](reference.md#engineconfig).
Accepted values range from `65_536` (64 KiB) to `14_680_064` (14 MiB), leaving headroom for native
and async frames inside the 16 MiB worker thread stack. Values outside that range fail at load time
with `LoadError.Invalid`. When omitted, the limit remains 8 MiB.

## Diagnose and recover from failures

After `CallError.Trap`, `CallError.Timeout`, `CallError.OutOfFuel`, or `CallError.Cancelled`,
the runtime discards the damaged Wasmtime store and starts a fresh instance on the next call.
Persistent variables and config stay intact. Call [`Plugin.reset`](reference.md#pluginreset) to
discard guest state, last-call diagnostics, and captured WASI buffers explicitly between calls.

Turn on `trace_traps: true` in [`EngineConfig`](reference.md#engineconfig) to inspect Wasm stack
frames with [`Plugin.last_trace`](reference.md#pluginlast_trace) after a trap. See
[Troubleshooting](troubleshooting.md#diagnose-runtime-failures) for common failure causes and remedies.

## What the limits do not do

Wasmtime makes sure that Wasm code stays in its own memory. That is the wall between your program and the plug-in, and a
defect in Wasmtime or in the C file of this SDK would be a hole in it. The project tests the C file with plug-ins that attack
it, but nobody has audited it. For code from an enemy, use a separate process also.
