# Differences from the Rust SDK

The Rust SDK is the library that most Extism hosts use. This page compares it with version {version} of this SDK. The comparison
is with version 1.42.0 of Extism.

## Not here

| Feature | What occurs |
| --- | --- |
| WASI, and `allowed_paths` | A module that needs WASI does not load. `allowed_paths` gives `Unsupported` |
| More than one module | `Unsupported` |
| A module from a `url` | `Unsupported`. Get the file yourself, and use `Manifest.new` |
| Stop a call from another task | Use a [time limit](limits.md#time) |
| Fuel limits | Use a [time limit](limits.md#time) |
| A compiled plug-in that many instances share | Each `Plugin.open` compiles the module again |
| Plug-ins in Haskell | They can fail, because the SDK does not call `hs_init` |

## Different on purpose

| | Rust SDK | This SDK |
| --- | --- | --- |
| After a trap | The next call uses the same instance | The next call starts a new instance |
| `max_pages` | One limit for all memories together. The plug-in stops at the limit | A limit for each memory. `memory.grow` gives -1, as Wasm says |
| `max_pages` and tables | No limit | The same limit, in bytes |
| HTTP | On | Off, until the program has [an HTTP client](http.md) |
| HTTP redirects | It follows them, and does not check the new host | It does not follow them. The plug-in gets the status |
| TLS | 1.2 and 1.3 | 1.3 |
| Private addresses | Allowed, if the host is allowed | Only with `extism.http.Unrestricted` |
| Host functions | Rust functions, with user data | One closure for each call |
| Log | The `tracing` crate | The service `std.Log` |

## The same

These follow Extism, and a test compares them:

- The input, the output, and the error message.
- The config and the variables, and the rule that an empty value is no value.
- The patterns in `allowed_hosts`, and the limit for the body of an answer.
- The headers of an HTTP answer, which the plug-in gets only if the host permits it.
- Fields in a manifest that nobody knows, which are an error.
