# Manifest, config and variables

A manifest says what to load, and what the plug-in may do.

## Make a manifest

Start with a file or with bytes, and add what you need:

```blood docs/snippets/manifest.blood#small
```

The reference has [all functions](reference.md#manifests).

## Read a manifest from JSON

Other Extism hosts use the same format:

```json
{
  "wasm": [{ "path": "plugin.wasm", "hash": "3b1f…" }],
  "config": { "greeting": "Good morning" },
  "allowed_hosts": ["example.com"],
  "timeout_ms": 2000,
  "memory": { "max_pages": 256, "max_var_bytes": 65536, "max_http_response_bytes": 1048576 }
}
```

```blood docs/snippets/manifest.blood#open_from
```

- A path starts at the current folder of the program, not at the folder of the manifest.
- In place of `path`, `data` can have the module as base64.
- A field with a wrong name is an error, `BadManifest`.
- Read only manifests that you trust. A `path` can name any file that your program can read.

## WASI

[Run a WASI command](wasi.md) shows how to build a guest and give it access to a folder.

A module built for `wasm32-wasip1` can import functions from `wasi_snapshot_preview1`. To supply these functions,
call [`with_wasi()`](reference.md#manifestwith_wasi) before you open the plug-in. This enables WASI Preview 1 for all
modules in the plug-in. It does not give them your arguments, environment, standard streams or folders.

For a trusted plug-in, use [`with_wasi_output()`](reference.md#manifestwith_wasi_output) to enable WASI and let
the plug-in write directly to your program's standard output and standard error. These bytes do not become the result
of `Plugin.call`. Standard input stays closed.

![A guest writes Hello! in both cases. The with_wasi option discards the output. The with_wasi_output option sends
the message to the host’s terminal. Both settings require separate permission for folder access.](pictures/wasi-output.svg)

The [reactor guide](wasi-streams.md) shows how to supply arguments, environment variables and input bytes,
and how to capture the two output streams separately. These options require SDK version 0.3.0 or later.

This example gives the plug-in read access to one folder and its contents. The plug-in sees it as `/data`.

```blood docs/snippets/manifest.blood#with_files
```

In JSON, the same mapping for a folder named `files` is `"allowed_paths": {"ro:files": "/data"}`.
The key names the folder on the host. **Without `ro:`, the plug-in can also change and delete files.**
Use an absolute host path if the working folder can change. The SDK opens the folders again after a trap.

A manifest cannot turn on WASI. With WASI off, `allowed_paths` has no effect. Before you turn it on, check every mapping.
Wasmtime opens real folders on the machine, even when your program uses `std.sys.MemFs`.

Call `_start` to run a command. A WASI exit with code 0 succeeds unless the plug-in set an error. A different code gives
`CallError.Plugin`. The next call gets a new instance. The SDK also initializes reactors and calls `hs_init(0, 0)` for Haskell.

## More than one module

Give each dependency a name. The main module imports its functions under that name.

```json
{
  "wasm": [
    { "name": "math", "path": "math.wasm" },
    { "name": "main", "path": "calculator.wasm" }
  ]
}
```

An unnamed module counts as `main`. If all modules have names and none is `main`, the last one is the main module.
The SDK rejects duplicate names and cycles. It links dependencies in the order that their imports require. Only the main
module supplies the functions you call with `Plugin.call`. In Blood, use [`with_module`](reference.md#manifestwith_module)
to add a dependency to a manifest.

## Download a module

The local loader refuses a `url`. With an [HTTP client](http.md), use
`extism.Manifest.from_json_with_http(json, ["plugins.example.org"])?` to allow downloads from a server you select.
The list comes from your program. The manifest's `allowed_hosts` applies only to requests from the running plug-in.

Use `url` in place of `path`. You can also set `method` and `headers`. The default method is GET. A download must have
a status from 200 to 299 and a body of at most 50 MiB. Use a trusted SHA-256 for each module.

## Check the module

Set `hash` in JSON or use [`with_hash`](reference.md#manifestwith_hash) for the main module.
Both `Plugin.open` and `CompiledPlugin.new` check the SHA-256 of every module that has a hash.
If any hash differs, the plug-in does not load.

## Config

![The host and the plug-in stand on opposite sides of the wall. The host writes to the config sign in a gap of the wall, and
the plug-in only reads it. Inside the plug-in room is a variables notebook that the plug-in reads and writes, while the wall
blocks the host from reading it.](pictures/config-variables.svg)

The config is a map from text to text. The plug-in can read it, but not change it. It cannot see a difference between an
empty value and no value.

Never put a secret into the config if you do not trust the plug-in.

With SDK version 0.7.0 or later, call `plugin.set_config("greeting", "Welcome")` between calls.
Only that instance sees the change. Use `plugin.remove_config("greeting")` to hide the key.
Use `plugin.restore_config()` to restore all settings from the manifest.

`plugin.reset()` keeps the current settings. A [pool](tasks.md#limit-concurrent-requests-with-a-pool)
restores the original settings when a request ends, even if it fails.

## Variables

A plug-in can keep data under a name, and read it in a later call. The variables stay as long as the plug-in is open, also
after a trap.

All variables together have a limit, 1 MiB if you do not change it. Each one counts its key, its value and 48 bytes. With
`with_max_var_bytes(0)`, the plug-in cannot keep variables. If a variable does not fit, the call fails with `VarsFull`, and
the old value stays.

The program cannot read the variables. To get data out of a plug-in, call one of its functions.
