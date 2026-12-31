# Limits

A plug-in cannot read your files or your memory. But it can use much time and much memory. Set limits for each plug-in that
you did not write:

```blood docs/snippets/manifest.blood#untrusted
```

| Limit | If you do not set it | At the limit |
| --- | --- | --- |
| `with_timeout_ms` | No limit | `CallError.Timeout` |
| `with_max_pages` | No limit. A usual, 32-bit memory ends at 4 GiB | The plug-in gets no more memory |
| `with_max_var_bytes` | 1 MiB | `CallError.VarsFull` |
| `with_max_http_response_bytes` | 50 MiB | `CallError.Http` |
| `with_allowed_host` | No host | `CallError.HttpNotAllowed` |

![The host calls a plug-in behind the wall in a room with a ceiling for with_max_pages and a clock for with_timeout_ms. The
plug-in runs in a circle and is stopped at the limit with Timeout.](pictures/limits.svg)

## Time

The limit is for one call. It includes the host functions and the HTTP requests of the call. A loop without end stops, and
the next call starts a [new instance](calls.md#after-a-failure) with fresh memory.

The SDK stops Wasm code between two steps. One step that fills a very large memory comes to its end first. `with_max_pages` keeps
such a step short, so set both limits.

A host function also comes to its end first. See [Host functions](host-functions.md#time).

## Memory

A page has 64 KiB, so 256 pages are 16 MiB. Extism has a memory of its own for input, output and variables that the plug-in
reads. It has the same limit. If the input does not fit, the call fails with `Trap`.

If a module starts with more memory than the limit, it loads, but each call fails with `Trap`.

The limit is for each memory, and not for all together. It also applies to each table. The Rust SDK is different here, see
[Differences](differences.md).

## Stack

The Wasm stack has 8 MiB. Deep recursion ends with `Trap`. This limit is fixed.

## What the limits do not do

Wasmtime makes sure that Wasm code stays in its own memory. That is the wall between your program and the plug-in, and a
defect in Wasmtime or in the C file of this SDK would be a hole in it. The project tests the C file with plug-ins that attack
it, but nobody has audited it. For code from an enemy, use a separate process also.
