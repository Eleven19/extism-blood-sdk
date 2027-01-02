# Plug-ins and tasks

One plug-in runs one call at a time. To run calls at the same time, open more plug-ins.

## Two calls at the same time

Each task opens a plug-in of its own:

![Two cases side by side. Left: Task 1 calls Plug-in 1 and Task 2 calls Plug-in 2 at the same time. Right: Task 1 and Task 2
both try to call one plug-in, and the compiler refuses the second mut use.](pictures/tasks.svg)

```blood docs/snippets/tasks.blood#Failed,count_alone,count_both
```

The compiler refuses a program that calls one plug-in from two tasks.

`std.tasks.PoolTasks` provides `std.tasks.Tasks`, with threads:

```blood docs/snippets/snippets_tests.blood#counts at the same time
```

## What a plug-in costs

Each open plug-in has its own memory and one worker thread. The thread sleeps between calls.
To share the compiled code, use [`CompiledPlugin.new`](reference.md#compiledpluginnew) once and call
`instantiate` for each instance. Each instance has its own variables and WASI state. You can close the
compiled plug-in while its instances are still open.

```blood
let code = extism.CompiledPlugin.new(move manifest)?
defer extism.CompiledPlugin.close(move code)
let first = code.instantiate([])?
defer extism.Plugin.close(move first)
let second = code.instantiate([])?
defer extism.Plugin.close(move second)
```

## Keep compiled code between runs

Use SDK version 0.6.0 or later. If your program often starts with the same
modules, Wasmtime can save compiled code on disk. Each instance still starts with fresh memory and variables.
For repeated calls in one process, keep the compiled plug-in open as shown above.

The disk cache is off by default. Use a directory that only trusted users can write to.
The cache holds native code. Keep the cache and any settings file outside folders that a guest can write to.
Only the host can select a cache. A JSON manifest cannot set it.

### Give the host a directory

In SDK version 0.9.0 or later, select `.Directory { path }` to use an application cache.
Give an absolute path. The SDK creates missing folders and writes a temporary Wasmtime settings file
in the cache directory. Each open uses a separate file, so two programs can start with the same new directory.
The SDK reserves the `extism-wasmtime` subdirectory for Wasmtime. Keep your own files outside this
subdirectory because Wasmtime can delete files there during cache cleanup.
If the SDK cannot create the directory or write the file, the open fails with `LoadError.Invalid`.

Run this example twice from the repository root. Replace the path with a directory of your own.
On Windows you can use `C:/Users/Ada/AppData/Local/boat/cache`. Pass the path as one argument.

```sh
blood run programs.cache.main -- "/home/ada/.cache/boat trips"
```

```blood docs/programs/cache.blood#main
```

Both runs print `Check passed.` The second run can reuse compiled code from the first run.

### Use a settings file

For SDK version 0.6.0 or later, or to control other cache settings, create a
[Wasmtime configuration file](https://docs.wasmtime.dev/cli-cache.html) such as `cache.toml`.
Set `directory` to an absolute path. Reserve that entire directory for Wasmtime and keep the TOML file outside it.

```toml
[cache]
directory = "/home/ada/.cache/boat"
```

```blood docs/snippets/tasks.blood#compile_cached
```

Pass the path of the TOML file to `compile_cached`. Close the returned object with `CompiledPlugin.close`.
You can also pass the same [`EngineConfig`](reference.md#engineconfig) as the third argument of `Plugin.open`.
A missing or invalid file gives `LoadError.Invalid`.

| Setting | Choices |
| --- | --- |
| `cache` | `.Disabled` by default. Use `.Default` for Wasmtime's user settings, `.File { path }` for your settings file or `.Directory { path }` for an application cache |
| `optimization` | `.Speed` by default. Use `.SpeedAndSize` to limit code growth or `.Off` to skip optimization |
| `parallel_compilation` | `true` by default. Set it to `false` to compile functions one at a time |
| `profiling` | Off by default. Set a sample interval and a limit for each call |
| `trace_traps` | Set to `true` to keep the Wasm stack after a trap |
| `debug_info` | Set to `true` to generate native debug information |
| `observability` | Use `.Metrics` for call totals or `.Trace` to also send events and spans to `std.Log`. The default is `.Off` |

See [Profiling and debugging](diagnostics.md) for a program that inspects two calls.

## Limit concurrent requests with a pool

Use SDK version 0.4.0 or later for pools and call measurements.
Use a pool when each request needs a fresh guest but you want to reuse the compiled code and worker threads.
For a session that must keep guest memory between requests, use one dedicated plug-in.

[`PluginPool.new`](reference.md#pluginpoolnew) takes compiled code, a list of host functions and the number
of workers. Each worker has a plug-in of its own. Start with a small number and set the [limits](limits.md)
on the manifest before compilation. A size of zero is an error.

```blood docs/snippets/tasks.blood#counted
```

Here is a test with a pool of two workers. The test module `PLUGIN` exports `count_vowels`.

```blood docs/snippets/snippets_tests.blood#reads call statistics inside a pool request
```

Pass the token to each scoped task. The owner keeps the pool open until all tasks finish.
[`try_with`](reference.md#pooltokentry_with) takes an idle worker. If all workers are in use, it returns
`PoolError.Busy` immediately. Let the caller retry later or put the request in a bounded queue.

The closure can make several calls to the same plug-in. Before it returns the worker, the pool
[resets the plug-in](calls.md#reset-a-plug-in), even when the closure fails. The next request gets fresh
memory, variables and WASI input. The config, folder permissions and plug-in ID stay the same.
Changes to files and external services remain. Keep cancellation handles inside the request that created them.

## Wait for a worker

SDK version 0.8.0 adds `wait_with` and `stats`. Use `wait_with` when you can wait
for a busy worker. Set the maximum wait in milliseconds. Zero allows only an immediate start.
Use `try_with` if you already handle `PoolError.Busy`.

![A request arrives while both workers are busy. The request can start when one worker returns.
If the wait expires first, the request leaves without calling the plug-in.](pictures/pool.svg)

```blood docs/snippets/tasks.blood#count_after_wait
```

This request waits up to 50 ms. The pool returns `PoolWaitError.Timeout` if no worker becomes
available in time. If the task scope is cancelled while the request waits, the pool returns
`PoolWaitError.Cancelled`. In either case the closure does not run.

The wait ends when the request gets a worker. Set [a separate time limit](limits.md#time) on the
manifest for each call. To stop a call that has already started, use [a cancellation handle](#stop-a-call).
Avoid waiting for a second worker while you hold the only worker in a pool.

## Read pool statistics

Call `pool.stats()` from the owner or `token.stats()` from a task. Both read the same pool.
Requests can start and end while you read the counters.

| Field | Meaning |
| --- | --- |
| `capacity` | Total number of workers |
| `idle`, `in_use` | Workers available and workers on loan |
| `waiting` | Requests waiting for a worker |
| `acquired` | Requests that got a worker, including requests that later failed |
| `busy` | Immediate refusals from `try_with` |
| `timed_out`, `cancelled` | Requests that stopped waiting because of the time limit or cancellation |

The last three rows show totals since the pool opened. A request can call several guest functions.
Use [call measurements](#measure-a-call) for the cost of one call.

## Run a batch

Give the batch a pool of its own. Use `std.tasks.PoolTasks` and limit the number of tasks to the
capacity of the pool. The results stay in input order. The outer result tells you if the request
got a worker. The inner result tells you if the call succeeded.

```blood docs/snippets/tasks.blood#count_batch
```

## Measure a call

Read [`last_call()`](reference.md#pluginlast_call) inside the closure. It has no value before the first call
or after a reset. Each call replaces the previous measurement, including a failed call.
To keep totals across requests or trace each call, see [Monitor plug-in calls](observability.md).

| Field | Meaning |
| --- | --- |
| `plugin_id` | Identifies this worker's open plug-in in the process |
| `elapsed_ns` | Time in the runtime, including guest initialization and host functions, in nanoseconds |
| `fuel_consumed` | Call fuel, excluding initialization. Absent when fuel is off |
| `memory_bytes` | Size of the main module's memory named `memory`, if exported. Other memories and host allocations are excluded |

## Compare startup and call costs

See [Host performance](performance.md) for native measurements and the steps to compare two reports.

In SDK version 0.10.0 or later, run the benchmark from the repository root. Use Python 3 to
build the host once and run it three times. On Windows, use `python` for `python3`.

```sh
python3 benchmarks/run.py
```

Open `dist/benchmarks.json`. The report includes the Git commit, local change status,
Blood and Wasmtime versions, system details and sample counts. Use `--runs 5` for five runs
or `--output first.json` to keep a separate report. Compare runs on the same machine with
the same settings. Keep results from an emulator separate from results on native hardware.

Each timing case checks a four-byte echo reply and skips five warm-up samples.
`median_ns` and `p95_ns` give the median and 95th percentile in nanoseconds per sample.

| Case | What one sample measures |
| --- | --- |
| `open` | Compile without a disk cache, open, call and close |
| `cold_open` | Open with a new empty cache, compile, call and close. This includes directory creation and cache writes |
| `cached_open` | Open, call and close with the cache that the warm-up calls filled |
| `instantiate` | Open from compiled code in memory, call and close |
| `pool` and `pool_wait` | Use `try_with` or `wait_with` on an idle worker, including cleanup |
| `batch_pool_1` and `batch_pool_4` | Complete 16 requests with up to four concurrent tasks and one or four workers, including scheduling, waits and cleanup |
| `warm_call`, `warm_metrics` and `warm_trace` | Call one open instance with monitoring off, with metrics, or with tracing |

For a batch, divide 16 by the duration in seconds to get requests per second.
The trace receiver accepts spans and counts events in memory. A receiver that formats
events or writes to a file can cost more.

The `allocations` section measures 100 calls per case in a separate process. It compares
bytes, text and JSON strings with 4 bytes or 64 KiB of input before JSON encoding.
The totals come from Blood's counters on the calling thread. They exclude allocations
inside Wasmtime and the C code. `heap_bytes` counts bytes allocated over all calls.
It does not give peak memory use.

For a single run with CSV output, use `blood run --release host_bench.main`.
Add `-- cache.toml` to test a Wasmtime cache file, `-- --cache-dir PATH` to test both
cache cases in an empty directory, or `-- --allocations` for the allocation counts.
Give an absolute path. The Python command removes its temporary caches after each run.
If you give a directory yourself, the benchmark leaves the caches there.

## Stop a call

Get a handle before the call and lend its token to a scoped task.

```blood
let handle = plugin.cancel_handle()
defer extism.CancelHandle.close(move handle)
let token = handle.token()
```

In the other task, call `token.cancel()`. It returns true if it requested a stop. If the plug-in is idle or closed,
it returns false and has no effect on later calls. A stopped call fails with `CallError.Cancelled`. The next call
starts a fresh instance. A host function or a blocking WASI operation must finish before the call can stop.

## A call blocks its thread

A call waits until the plug-in is ready. In a program with `PoolTasks`, it uses one thread of the pool for that time. A
[time limit](limits.md#time) can stop a loop in Wasm.

## A plug-in that waits for another one

A plug-in can ask your closure for something, and the closure can [call a second plug-in](shared.md#connect-them). Both calls
are then open, but only one of them works at a time, so you do not need a task for that. The time limit of the first plug-in
[includes the second one](failures.md#time).
