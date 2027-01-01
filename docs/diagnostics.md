# Profiling and debugging

If a call takes too long, sample the guest to find the function that keeps running.
If the call traps, read the Wasm stack to see how it got there.
For elapsed time, fuel and memory alone, use [call measurements](tasks.md#measure-a-call).

These options are in the development version. The host selects them in
[`EngineConfig`](reference.md#engineconfig) when it opens or compiles a plug-in.
All three are off by default. A JSON manifest cannot turn them on.

## Try two calls

Run this command from the root of the SDK repository. Use a new file name.
The example replaces the file if it exists.

```sh
blood run programs.diagnostics.main -- guest.json
```

The first call scans tickets in an endless loop. A 300 ms time limit stops it.
The host saves the profile before it makes the next call.
The second call checks a ticket. The function `reject` traps.

```text
Saved 19 samples.
tickets.reject (#1)
tickets.check (#2)
```

The sample count can vary. Read the trace from the top down.
The trap occurred in function 1, `reject`. Function 2, `check`, called it.

```blood docs/programs/diagnostics.blood#main
```

## Find the slow function

1. Open [Firefox Profiler](https://profiler.firefox.com/). Load the local file `guest.json`.
2. Select the call tree and find `scan`. The samples show where the guest was running when the timer fired.
3. For your own plug-in, start with a function that appears in many samples. Inspect its callers to see which path takes time.

The SDK keeps the profile in memory. Only the example writes the file.
Check the names of modules and functions before you share a profile.

| Setting | Effect |
| --- | --- |
| `interval_ms` | Target time between samples. The default is 1 ms. Use a positive value. |
| `max_samples` | Number of samples to keep per call. The default is 1000. Use 1 to 10000. |

When `limit_reached` is true, sampling has stopped. The call can continue.
Set a separate [time or fuel limit](limits.md) to stop a call.
A short call can finish with zero samples. The system timer and time in host functions
can increase the gap between samples. The profile shows guest stacks. It does not measure host CPU use.

## Read a trap

Set `trace_traps: true` to keep up to 16 Wasm frames, starting at the trap.
You can use this setting without profiling. If a name is missing, use the function index
and the byte offset in the module when available. Each name keeps at most 256 bytes.
The SDK replaces incomplete UTF-8 characters when it reads the name.

Each plug-in instance keeps its own results. Read `last_trace()` or `last_profile()`
before the next call, reset or close. Keep the returned copy if you need it later.
A call that never starts guest execution can have no profile. If Wasmtime has no frames,
the trace is empty.

## Use a native debugger

Build the guest with DWARF debug information. For example, use `-g` with Clang.
Set `debug_info: true` and `optimization: .Off` in the engine settings before compilation.
Run the host under a debugger that supports Wasmtime's generated code.
Set a breakpoint in a guest source file and call the exported function from the host.
See [Wasmtime's native debugger guide](https://docs.wasmtime.dev/examples-debugging-native-debugger.html)
for GDB and LLDB instructions and platform requirements.

Generating debug information takes time and memory. Turn it off when you measure normal performance.
