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

Each open plug-in has its own compiled code, its own memory and one thread. The thread sleeps between two calls. To open a
plug-in is slow, compared with a call. In a server, keep some plug-ins open and use them again.

## A call blocks its thread

A call waits until the plug-in is ready. In a program with `PoolTasks`, it uses one thread of the pool for that time. With a
[time limit](limits.md#time), it cannot use the thread without end.

## A plug-in that waits for another one

A plug-in can ask your closure for something, and the closure can [call a second plug-in](shared.md#connect-them). Both calls
are then open, but only one of them works at a time, so you do not need a task for that. The time limit of the first plug-in
[includes the second one](failures.md#time).
