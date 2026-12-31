# The Blood you need

You know Extism, but Blood is new to you. This page explains the ideas that each host program uses. For the rest of the
language, run `blood guide`.

## A function says what it needs

A Blood function cannot use a plug-in in secret. Its type lists each service that it uses:

```blood docs/snippets/calls.blood#vowels
```

`needs` means: whoever calls this function must have these services. A call of a plug-in needs three:

| Service | Use |
| --- | --- |
| `extism.Wasmtime` | Runs the plug-in |
| `extism.Http` | Sends the requests of the plug-in, or refuses them |
| `std.Log` | Gets the log messages of the plug-in |

## `provide` connects services

At the start of the program, `provide` selects the code behind each service:

![A function has three empty places from its needs: Wasmtime, Http and Log. At the start of a program, extism.Live fills Wasmtime
and Http, and Log.Null fills Log. A test can fill the same places with Wasmtime, a fake Http client and a test
log.](pictures/provide.svg)

```blood docs/programs/start.blood#main
```

`std.sys.Host` is the operating system. `extism.Live` has `Wasmtime` and an `Http` that refuses all requests. A test can
select others.

## `fails` says what can go wrong

The type of a function also lists its errors. The caller must do something with each of them:

| You write | It means |
| --- | --- |
| `plugin.call(..)?` | Pass the error to my caller. |
| `plugin.call(..) ?? other` | Use `other` if it fails. |
| `plugin.call(..) catch { .. }` | Do something for each error. |
| `try plugin.call(..)` | Give me a `Result`, with the value or the error. |

## A plug-in must be closed

A `Plugin` is a `linear` value. The compiler makes sure that each one is used up exactly one time, with
[`Plugin.close`](reference.md#pluginclose). Write `defer` directly after `open`, and it closes on all paths.

A call changes the plug-in, so a function that calls it takes `mut plugin`. Thus two tasks cannot call one plug-in at the
same time, and a host function cannot call its own plug-in. The compiler refuses both.

## Small things that look strange

- The last expression of a function is its result. There is no semicolon.
- `{ call => .. }` is a function without a name. It can use the variables around it.
- `"Hello, $name"` puts a value into text.
- `.None` is short for `Option.None` where the type is known.
- There are no imports. You write `extism.Plugin` in full.
