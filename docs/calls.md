# Calls and failures

A plug-in exports functions. Each takes bytes and returns bytes.

## Call a function

| Function | Input | Output |
| --- | --- | --- |
| [`call`](reference.md#plugincall) | Bytes | Bytes |
| [`call_text`](reference.md#plugincall_text) | Text | Text |
| [`call_json`](reference.md#plugincall_json) | A type that derives `std.Json` | A type that derives `std.Json` |
| [`call_with`](reference.md#plugincall_with) | Bytes | Bytes, and you answer [host functions](host-functions.md) |

Open a plug-in one time and call it many times. To open it takes some milliseconds, because Wasmtime compiles the module. A
call only runs it:

```blood docs/snippets/calls.blood#vowels
```

A plug-in can keep data from one call to the next. [Config and variables](manifest.md#variables) tells you more.

## Use JSON

```blood docs/snippets/calls.blood#Order,Receipt,receipt
```

If the output does not fit the type, the call fails with `BadOutput`.

## Ask if a function is there

```blood docs/snippets/calls.blood#best
```

`has(name)` tells you if a function exists. With SDK version 0.7.0 or later, use `can_call(name)`
to check that the function also takes no parameters and returns either nothing or one `i32`.
The SDK passes the input and output through Extism memory.

Both `CompiledPlugin` and `Plugin` have `can_call(name)` and `exported_functions()`.
The list gives the name, parameter count, result count and `callable` flag for each exported
function of the main module. You can inspect it before you supply host functions.
Inspection does not run the guest. A compatible function can still fail when it runs.
To check the functions that the plug-in needs from your host, see [Inspect a plug-in](inspection.md).

## Handle a failure

Each call can fail with a [`CallError`](reference.md#callerror):

```blood docs/snippets/calls.blood#explain
```

These are all of its cases:

| Error | What occurred |
| --- | --- |
| `Plugin` | The plug-in reported an error, or returned a code that is not 0 |
| `Trap` | The plug-in did something that Wasm does not permit, or used all of its memory or stack |
| `Timeout` | The call took more time than the manifest allows |
| `OutOfFuel` | The plug-in used its fuel budget during initialization or a call |
| `Cancelled` | The host stopped the call with a cancellation token |
| `NoFunction` | The plug-in does not export the function |
| `BadSignature` | The function takes parameters, or its result is not one `i32` |
| `BadReply` | Your answer to a host function has the wrong type, or you did not use `call_with` |
| `VarsFull` | The variables would be larger than the manifest allows |
| `HttpNotAllowed` | The manifest does not allow the host of an HTTP request |
| `Http` | The program has no HTTP client, or the request got no answer |
| `BadOutput` | The output is not the text or JSON that you asked for |

## Print a failure

If `main` fails, Blood prints the type of the error, and no more. Each error has a text form, so a program for people prints it:

```blood docs/programs/report.blood#main
```

For a function that is not there, this prints `The call failed: CallError.NoFunction { name: count }`.

## After a failure

You can always call the plug-in again. What it still knows depends on the error:

![Two cases side by side. Left: after a Plugin error, the next call uses the same instance and keeps its memory. Right: after a
Trap or Timeout, a fresh instance with new memory replaces the broken one. Below both, the config sign and the variables
notebook stay.](pictures/after-failure.svg)

- After `Plugin`, `NoFunction`, `BadSignature` and `BadOutput`, the plug-in came to its normal end. It keeps its memory. A command or a WASI exit always ends the instance.
- After all others, it stopped in the middle of its work, and its memory can be damaged. The next call starts a new
  instance. The config and the variables stay.

## Reset a plug-in

In version 0.3.0 or later, call [`plugin.reset()`](reference.md#pluginreset) to start over.
It clears guest memory, Extism variables, captured streams and the last HTTP response data. It keeps the config,
permissions, host functions and cancellation handle. It does not undo changes to files or other external services.
The next call initializes the guest again. The [gate example](wasi-streams.md) shows what happens to standard input.

Use [`plugin.id()`](reference.md#pluginid) to identify the open plug-in in your logs. Two instances of the same
compiled module have different IDs. The ID stays the same after a reset. It is local to your process.
