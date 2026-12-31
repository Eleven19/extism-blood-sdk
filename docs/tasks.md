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
