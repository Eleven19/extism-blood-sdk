# Monitor plug-in calls

How many calls failed? Was the guest out of fuel, or did the host stop it?
Use the development version of the SDK to get these answers without saving the data in each call.
You can keep the measurements in your program or send them to your own monitoring system.

## Try three calls

Run this command from the root of the SDK repository. The program includes a small guest.
You do not need a monitoring service.

```sh
blood run programs.monitor.main
```

The first ticket check succeeds. The second call traps. The host catches the error and
makes a third call. The SDK starts a fresh guest and keeps the counters for the open plug-in.

![The first call succeeds, the second traps and the third succeeds with a fresh guest.
The host records three calls and one failure.](pictures/observability.svg)

The trace goes to standard error. The summary goes to standard output.

```text
The guest trapped. The next call starts a fresh instance.
3 calls, 1 failed, 1 trapped
```

```blood docs/programs/monitor.blood#main
```

## Choose what to collect

Set `observability` in [`EngineConfig`](reference.md#engineconfig) when you open or compile the plug-in.
A JSON manifest cannot select this setting.

| Setting | What you get |
| --- | --- |
| `.Off` (default) | The usual [measurements for the last call](tasks.md#measure-a-call). No counters or call events |
| `.Metrics` | Also keep totals and the last event in the open plug-in |
| `.Trace` | Also send structured events and spans to your `std.Log` layer |

To try local measurements only, change `.Trace` to `.Metrics` in the example.
The summary stays the same. You can use `std.Log.Null` if you do not need log messages.

## Read the result

[`p.last_event()`](reference.md#pluginlast_event) gives you the sequence number, the outcome and the
measurements for one completed call. The sequence starts at 1. A call that returns invalid text or JSON
counts once, with the outcome `bad_output`. The host still gets the original error.

[`p.metrics()`](reference.md#pluginmetrics) gives you totals since you opened this plug-in.
Read them before you close it.

| Field | What it measures |
| --- | --- |
| `calls`, `failures` | All completed calls and the number that failed. A trap counts as one failure |
| `traps`, `timeouts`, `cancellations`, `out_of_fuel` | Separate counts for four causes of failure |
| `elapsed_ns` | Total time in the runtime, including guest initialization and host functions. This excludes pool waits and output decoding |
| `fuel_consumed` | Total call fuel, excluding initialization. Absent if [fuel](limits.md#fuel) is off |
| `peak_memory_bytes` | Largest size of the main module's `memory` export seen at the end of a call. Absent if no sample is available |

A reset clears the last event. It keeps the counters and sequence number.
Each [pool worker](tasks.md#limit-concurrent-requests-with-a-pool) has its own counters.
Read the event inside `try_with` or `wait_with` before the pool resets the guest.
Use pool statistics to count requests that never got a worker.

## Connect your monitoring system

Provide a `std.Log` layer and select `.Trace`. Match the target `extism.call` exactly.
At level `Info` you can see the start and end of each call. For example, the second call can give these events.

```text
INFO  extism.call: started span=99f758cb4cc55ede plugin_id=1 sequence=2
WARN  extism.call: finished span=99f758cb4cc55ede plugin_id=1 sequence=2 outcome=trap elapsed_ns=1839700 fuel_consumed=86 memory_bytes=65536
```

1. Pair the events by `plugin_id` and `sequence` within one process. If your layer accepts spans,
   both events also have the context of the `extism.call` span.
2. Count only `finished` events. Success uses `Info`. All failures use `Warn`.
   A filter set to `Warn` gives you failures alone. It cannot give you the total number of calls.
3. Group by [outcome](reference.md#calloutcome) and record `elapsed_ns` for each call.
   If you see `metered=false` or `memory_exported=false`, skip that measurement. A missing sample differs from zero.

Use `elapsed_ns` to compare time in the runtime. The span also covers work in the host,
such as decoding JSON and sending the events. Its `duration_ns` can be larger.

Use [`CallOutcome.label()`](reference.md#calloutcomelabel) to get the same labels from a local event.

| Outcome | Meaning |
| --- | --- |
| `success` | The call succeeded |
| `plugin_error` | The guest reported an error |
| `trap` | The guest trapped |
| `timeout`, `cancelled`, `out_of_fuel` | The call reached its time limit, the host cancelled it, or it used all its fuel |
| `no_function`, `bad_signature` | The function was missing or had an incompatible signature |
| `bad_output` | The host could not decode the result |
| `host_error` | A host function failed or gave an invalid reply |
| `vars_full`, `http_error` | A variable exceeded the storage limit, or an HTTP request failed or was refused |

## Protect private data

The SDK excludes function names, inputs, outputs, configuration, variables and error messages from
these events and spans. A guest can still write its own [log messages](logging.md) to the target `extism`.
Keep those messages separate if they can contain private data.
