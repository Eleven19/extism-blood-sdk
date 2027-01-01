# Host functions

A plug-in can call functions that only your program has. In a Blood host, such a function is a closure.

## One function

Most host functions take one block of bytes and return one. The complete example gives the plug-in a function that writes
text in capital letters:

```blood examples/loud/loud.blood#Voice,Capitals,louder
```

![The plug-in loud sends shout("hello") through a gap in the wall to the closure inside the host. The closure calls its Voice
service, Capitals, and the host sends "HELLO" back through the wall to the plug-in.](pictures/closure.svg)

1. [`HostFn.block`](reference.md#hostfnblock) says that the plug-in can import `shout`. A plug-in that imports a function which is not
   in the list does not load.
2. [`call_with`](reference.md#plugincall_with) calls the plug-in. Each time that it calls `shout`, the closure runs.
3. [`call.text()`](reference.md#hostcalltext) is the first argument. The result of the closure goes back to the plug-in.

The closure is ordinary code. It can use services, such as `Voice` above, and the variables of the function around it. You do
not see blocks or offsets: the SDK copies the bytes.

## More functions and other types

Give each function its parameters and its result. One closure answers all of them, and `call.name` says which one it is:

```blood docs/snippets/host.blood#host_functions,report
```

The types are those of the plug-in:

| [`ValType`](reference.md#valtype) | In the plug-in | In the closure |
| --- | --- | --- |
| `.Block` | An `i64`, the offset of a block of Extism | `Value.Block`, with the bytes |
| `.I32` and `.I64` | An `i32` or `i64` | `Value.I32` or `Value.I64` |
| `.F32` and `.F64` | An `f32` or `f64` | `Value.F32` or `Value.F64` |

A closure can return text, bytes, a number, `()` or a [`Value`](reference.md#value). If its type is not the type of the function,
the call fails with `BadReply`. If the paths of the closure have different types, use `Value` for all, as above.

A plug-in in another language can import from a module with a different name. Set the field `module` of `HostFn` for that.

## Return several values

With SDK version 0.5.0 or later, a host function can return up to 16 values.
For example, a ticket office can return a seat number and a passenger name in one call. The plug-in
imports `seat` with two results, an `i32` for the number and an `i64` for the name block.

```blood docs/snippets/snippets_tests.blood#returns a seat number and a name
```

Set `result` to the first type and put the rest in `more_results`, in order.
With [`call_with_results`](reference.md#plugincall_with_results), the closure returns a list for every
host function. Use an empty list for no results and a list of one value for one result. If the count
or a type is wrong, the call fails with `BadReply`. The plug-in receives the values only after all checks pass.

The plug-in still sends one output block to the host. Use [`call_with`](reference.md#plugincall_with)
as before if each host function returns at most one value.

## Fail in a host function

The closure can fail with an error type of your own. The plug-in stops, and `call_with` gives that same error to its caller,
next to `CallError`. In the example, `Problem.NoUser` does this:

```blood docs/snippets/snippets_tests.blood#gives the problem of the closure to the caller
```

If the plug-in must know about the problem, do not fail. Return an answer that describes it.

## Time

The time limit of the plug-in includes your closure. The SDK does not stop the closure. If it comes back too late, the
plug-in stops, and the call fails with `Timeout`.

With SDK version 0.7.0 or later, `call.plugin_id` identifies the instance that called your host function.
`call.remaining_ms` gives the whole milliseconds left when your closure starts.
`.None` means the call has no deadline. With `.Some(0)`, less than one millisecond remains or the
deadline has passed. Avoid starting more work in this case. The value does not count down as you work.

## Call another plug-in

The closure can call a second plug-in, and give its answer to the first one. Thus plug-ins can use each other, and your
program decides how. [Share one plug-in](shared.md) shows it, in an application with many plug-ins.
