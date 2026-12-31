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
- Version {version} loads one module, and not from a `url`. It has no WASI, so `allowed_paths` must be empty. Otherwise, the
  error is `Unsupported`.

## Check the module

With `hash` in JSON or [`with_hash`](reference.md#manifestwith_hash), `Plugin.open` calculates the SHA-256 of the module. If it is
different, the plug-in does not load.

## Config

![The host and the plug-in stand on opposite sides of the wall. The host writes to the config sign in a gap of the wall, and
the plug-in only reads it. Inside the plug-in room is a variables notebook that the plug-in reads and writes, while the wall
blocks the host from reading it.](pictures/config-variables.svg)

The config is a map from text to text. The plug-in can read it, but not change it. It cannot see a difference between an
empty value and no value.

Never put a secret into the config if you do not trust the plug-in.

## Variables

A plug-in can keep data under a name, and read it in a later call. The variables stay as long as the plug-in is open, also
after a trap.

All variables together have a limit, 1 MiB if you do not change it. Each one counts its key, its value and 48 bytes. With
`with_max_var_bytes(0)`, the plug-in cannot keep variables. If a variable does not fit, the call fails with `VarsFull`, and
the old value stays.

The program cannot read the variables. To get data out of a plug-in, call one of its functions.
