# Troubleshooting

Find the text of the message, and do what it tells you.

## Build errors

### requires capabilities, or add to grants

`extism.http` uses packages of Blood that need the network, the clock and files. Your `package.blood` must permit that. Copy the
`Grant` lines from [Turn it on](http.md#turn-it-on).

### linear value `plugin` must be consumed before scope exit

A path of the function does not close the plug-in. Write this line directly after `open`:

```blood
defer extism.Plugin.close(move plugin)
```

### call mutably borrows `plugin` while another argument also uses it

A host function cannot call its own plug-in, because the plug-in waits for its answer. Open a second one for that.

## The program ends with an error

### blood failure: extism.LoadError, or extism.CallError

Your `main` passed the error on, and Blood prints only its type. Catch the error and print it. See
[Print a failure](calls.md#print-a-failure).

## Errors when you load a plug-in

### the plug-in needs the function `…` of `extism:host/user`

The plug-in imports a function that is not in the list of `Plugin.open`. Add a `HostFn` with this name. See
[Host functions](host-functions.md#one-function).

### the plug-in needs `…` with a different type

The parameters or the result of your `HostFn` are not those of the plug-in. A block is `.Block`, and not `.I64`.

### the plug-in needs the function `…` of `wasi_snapshot_preview1`

The plug-in needs [WASI Preview 1](wasi.md). Check the folders in `allowed_paths`, then call `with_wasi()` on the manifest.

### LoadError.BadHash

The module is not the one that the manifest describes. `actual` is the SHA-256 of the file that you have.

### unknown field

The manifest has a field that this SDK does not know. Look for a wrong name.

## Errors when you call a plug-in

### CallError.BadReply

The plug-in called a host function, and got no correct answer. Use [`call_with`](reference.md#plugincall_with) and not `call`, and
return the type that `HostFn` says.

### CallError.HttpNotAllowed

The manifest does not allow the server. See [Allow servers](http.md#allow-servers). A redirect is a new request, and it needs its
own host in the list.

### HttpError.NoClient

The program provides `extism.Live`, which has no HTTP client. Provide [`extism.http.Live`](http.md#turn-it-on).

### RequestError.Insecure

The plug-in sent a clear `http` request. `extism.http.Live` permits only `https`. See
[Use `http` or a local server](http.md#use-http-or-a-local-server).

### a TLS failure with a server that works in a browser

The server possibly has only TLS 1.2. Blood's client needs TLS 1.3.

### CallError.Trap

The plug-in stopped. The message has the reason and the functions that ran. `unreachable` frequently means that the plug-in
found a defect in itself, or that it got no more memory. In the second case, use a larger `with_max_pages`.

### the output is not UTF-8

`call_text` got other bytes. Use `call`.

## Diagnose runtime failures

| Failure | Likely cause | What to do |
| --- | --- | --- |
| `CallError.Trap` with `trap == 0` | Stack overflow from deep recursion or a tight `max_wasm_stack_bytes` | Check guest recursion or raise `EngineConfig.max_wasm_stack_bytes` (default 8 MiB, up to 14 MiB). The next call starts a fresh instance automatically |
| `CallError.Trap` on first call with linked modules | A module exceeded `max_memories`, `max_instances`, `max_tables`, or `with_max_pages` | Count the Extism kernel plus every linked module in `EngineConfig` limits and verify `with_max_pages` |
| `CallError.Timeout` | Infinite loop or slow host/WASI operation | Pair `with_timeout_ms` with `with_fuel` and `with_max_pages`. Remember a running host function finishes before the timeout takes effect |
| `CallError.OutOfFuel` | Call or module start exhausted its fuel budget | Read `plugin.fuel_consumed()` and adjust `with_fuel` or `with_initialization_fuel` |
| `CallError.Cancelled` | Another task called `CancelToken.cancel()` | The damaged store is discarded; the next call or pool checkout receives a fresh instance |
| `LoadError.Invalid` with `max_wasm_stack_bytes` | Value is below `65_536` (64 KiB) or above `14_680_064` (14 MiB) | Choose a value inside `[65_536, 14_680_064]` or leave it `.None` for the 8 MiB default |

Enable `EngineConfig { trace_traps: true }` and read [`Plugin.last_trace()`](reference.md#pluginlast_trace) after a trap to see the Wasm frames that failed. Call [`Plugin.reset()`](reference.md#pluginreset) to discard guest state and release captured WASI output buffers between requests.
