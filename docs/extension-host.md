# Build an extension host

An application often loads plug-ins from a folder, checks their versions and dependencies, calls typed JSON functions,
and updates a plug-in without dropping active requests.

This repository includes an optional helper package (`extensions/host`, package name `extism.extensions`) and a
Morphir-inspired CLI example (`examples/ext_host`). Core SDK users do not depend on `extism.extensions` unless they
choose to add it.

## Optional helper package

`extism.extensions` builds on `extism.CompiledPlugin`, `check_compatibility`, `exported_functions`, and typed
`call_json` calls:

- **Discovery (`discover_dir`)**: Finds `.wasm` and `.wat` files in a folder in sorted order and reads an optional
  sidecar file in JSON (`<name>.config.json`), TOML (`<name>.config.toml`) or YAML (`<name>.config.yaml` or
  `<name>.config.yml`) for `wasi`, `timeout_ms`, `max_pages` and `config`. If more than one sidecar format exists
  for the same plug-in, discovery fails rather than guessing.
- **Contract negotiation (`ContractRange`, `SemVer`)**: Calls each plug-in's `describe` export to read a typed
  `PluginDescriptor`, validates `MAJOR.MINOR.PATCH` semantic versions, and verifies that the offered contract version
  falls inside the host's supported range.
- **Static compatibility checks**: Runs `CompiledPlugin.check_compatibility` and `exported_functions` before
  instantiating workers. Plug-ins with unknown host imports, wrong signatures, disabled WASI or missing exports fail
  before guest code runs.
- **Dependency resolution (`Registry`)**: Topologically sorts discovered plug-ins by `depends_on`, verifies that every
  dependency is registered with a major-compatible semantic version, and detects missing dependencies or cycles.
- **Typed JSON calls (`SlotToken.call_json`)**: Encodes requests and decodes responses with Blood's `@derive(std.Json)`
  and resets each worker after every call.

## Safe concurrent replacement

`ExtensionSlot` and `Registry.replace` replace a plug-in without interrupting active calls:

1. **Validate first**: The host compiles the replacement, checks imports and exports, opens fresh workers, calls
   `describe`, negotiates the contract version, checks the replacement's own dependencies, and checks that no
   registered dependent would break (for example, rejecting a `1.x -> 2.0.0` jump when another plug-in needs `>=1.0.0`).
   If any check fails, the candidate workers close immediately and the working version stays active.
2. **Switch new calls immediately**: After validation passes, the slot increments its generation, closes idle workers
   from the old generation, and queues the new workers. New calls immediately run on the replacement.
3. **Drain active calls**: Calls already running on the old generation finish undisturbed and return their results.
   When the last in-flight old worker finishes and closes, `replace` returns the new `SlotInfo`.

## Morphir-inspired CLI example

`examples/ext_host` models a Morphir IR extension host with three plug-ins in `examples/ext_host/plugins/`:

- `normalize` (`1.0.0`): Canonicalizes IR package and module names.
- `lint` (`1.0.0`, depends on `normalize >= 1.0.0`): Validates IR naming and type rules.
- `codegen` (`1.0.0`, depends on `normalize >= 1.0.0`): Generates Blood IR bindings.

Run the CLI commands from the repository root:

```sh
# 1. Discover and register plug-ins in dependency order
blood run ext_host.main -- list examples/ext_host/plugins

# 2. Run a typed JSON IR call
blood run ext_host.main -- run examples/ext_host/plugins codegen Morphir.SDK Order Order Trade

# 3. Demonstrate safe live replacement (reject bad contract, drain v1, switch to v1.1.0)
blood run ext_host.main -- replace \
  examples/ext_host/plugins codegen \
  examples/ext_host/candidates/codegen-bad-contract.wat \
  examples/ext_host/candidates/codegen-v1.1.0.wat \
  Morphir.SDK Order
```

Run `python3 examples/ext_host/check.py` to verify all three commands end to end.

See also [Inspect a plug-in](inspection.md), [Plug-ins and tasks](tasks.md) and [Change the contract](versions.md).
