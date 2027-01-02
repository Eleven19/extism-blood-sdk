# Build an extension host

At the end of this page, you can run an extension host that finds plug-ins in a folder, checks their contracts and
dependencies, calls typed JSON functions, and replaces a plug-in while active calls finish.

An extension host loads plug-ins that it did not know at compile time. This repository provides an optional helper
package (`extensions/host`, package name `extism.extensions`) and a Morphir-inspired CLI example
(`examples/ext_host`). Core SDK users do not depend on `extism.extensions` unless they choose to add it.

![A folder icon labeled plugins contains codegen.wat, lint.wat and z_normalize.wat, with JSON, TOML and YAML sidecar
badges underneath. In the middle, the blue Host with a notebook calls describe and sorts dependencies. On the right,
the Registry loads normalize 1.0.0 with an IR blueprint first, then codegen 1.0.0 with a gear and lint 1.0.0 with a
validation shield after it. Plug-ins register in dependency order, not filename order.](pictures/ext-discovery.svg)

## Run it

The CLI example models a Morphir IR extension host with three plug-ins in `examples/ext_host/plugins/`:

- `normalize` (`1.0.0`): Canonicalizes IR package and module names.
- `lint` (`1.0.0`, depends on `normalize >= 1.0.0`): Checks IR naming and type rules.
- `codegen` (`1.0.0`, depends on `normalize >= 1.0.0`): Generates Blood IR bindings.

From the repository root, discover and register the folder:

```sh
blood run ext_host.main -- list examples/ext_host/plugins
```

Even though `z_normalize.wat` sorts last by filename, `normalize` registers first because both `codegen` and `lint`
depend on it:

```text
ID	VERSION	CONTRACT	KIND	DEPENDS_ON	DESCRIPTION
normalize	1.0.0	v1	transform	-	Canonicalize Morphir IR package and module names
codegen	1.0.0	v1	codegen	normalize>=1.0.0	Generate Blood types from Morphir IR
lint	1.0.0	v1	validator	normalize>=1.0.0	Check Morphir IR naming and type rules
```

Next, send a typed IR document to `codegen`:

```sh
blood run ext_host.main -- run examples/ext_host/plugins codegen Morphir.SDK Order Order Trade
```

```json
{"plugin":"codegen","version":"1.0.0","target":"blood","summary":"Generated Blood IR bindings (v1.0.0)","diagnostics":[]}
```

Now run the live replacement demo. It holds an active `v1.0.0` call in flight, tries an invalid candidate
(`contract_version: 99`), then swaps in `v1.1.0` while the first call is still running:

```sh
blood run ext_host.main -- replace \
  examples/ext_host/plugins codegen \
  examples/ext_host/candidates/codegen-bad-contract.wat \
  examples/ext_host/candidates/codegen-v1.1.0.wat \
  Morphir.SDK Order
```

```text
active before: codegen@1.0.0 (gen 1)
in-flight call started on gen 1
rejected bad candidate: ExtensionError.UnsupportedContract { offered: 99, min_supported: 1, max_supported: 1 }
kept active: codegen@1.0.0 (gen 1)
new call result: codegen@1.1.0 -> Generated documented Blood IR bindings (v1.1.0)
in-flight call finished: codegen@1.0.0 -> Generated Blood IR bindings (v1.0.0)
replacement drained: codegen@1.1.0 (gen 2, replacements 1)
```

Run `python3 examples/ext_host/check.py` to verify all three commands in one step.

## Find and order plug-ins

`discover_dir` scans a folder for `.wasm` and `.wat` files in sorted filename order and looks for an optional sidecar
configuration file next to each module:

- `<name>.config.json` (JSON)
- `<name>.config.toml` (TOML)
- `<name>.config.yaml` or `<name>.config.yml` (YAML)

All three formats accept the same four fields: `wasi`, `timeout_ms`, `max_pages` and `config`.

```toml
wasi = false
timeout_ms = 500
max_pages = 128

[config]
mode = "strict"
```

```yaml
wasi: false
timeout_ms: 500
max_pages: 128
config:
  mode: strict
```

If a folder contains more than one sidecar format for the same plug-in stem (for example, both `codegen.config.json`
and `codegen.config.toml`), `discover_dir` fails instead of guessing. Unknown keys and wrong value types also fail with
`ExtensionError.BadDescriptor`.

```blood extensions/host/registry.blood#DiscoveredPlugin,discover_dir
```

`Registry.register_directory` probes each discovered module and sorts the list by `depends_on` so every dependency is
registered before the plug-ins that need it.

## Check before you trust

Every plug-in passes three gates before it can handle a call:

![Three sequential gates inside the blue Host room guarded by a validation shield. Gate 1 uses a notebook to check
Imports and exports with no guest run; a broken plug-in with a missing import is refused below. Gate 2 checks the
Contract paper via describe and range check; a sorry plug-in offering api 99 is refused below. Gate 3 checks Deps on
the IR blueprint with SemVer and no cycles; a sorry plug-in with a bad dependency or cycle is refused below. Only a
plug-in that passes all three gates reaches the Active slot with its codegen gear ready for call_json. Any failed gate
closes candidate workers without touching live slots.](pictures/ext-gates.svg)

1. **Imports and exports**: The host compiles the module and runs `CompiledPlugin.check_compatibility` and
   `exported_functions`. Unknown host imports, wrong signatures, disabled WASI, and missing `describe` or entry exports
   fail before guest code runs.
2. **Contract version**: The host calls `describe` to read a `PluginDescriptor`, parses its `MAJOR.MINOR.PATCH` version,
   and checks that `contract_version` is inside the host's `ContractRange`.
3. **Dependencies**: The registry checks that every entry in `depends_on` is already registered with the same major
   version and at least the declared minimum minor and patch version.

```blood extensions/host/contract.blood#ContractRange,PluginDescriptor
```

| Error variant | When the host refuses the plug-in |
| --- | --- |
| `IncompatibleImports` | A host import is missing, has the wrong signature, or needs WASI when WASI is off |
| `MissingExport` | The module does not export `describe` or its declared `entry` function |
| `UnsupportedContract` | `contract_version` is outside the host's `ContractRange` |
| `MissingDependency` | A required dependency ID is not registered |
| `IncompatibleDependency` | The registered dependency has a different major version or a lower version than required |
| `CyclicDependency` | Two or more discovered plug-ins depend on each other |
| `DependentWouldBreak` | A proposed replacement changes the major version while another registered plug-in still depends on the old major |

## Call with typed JSON

Once registered, callers look up a copyable `SlotToken` and send Blood structs that derive `std.Json`. After each call,
the slot resets guest memory and restores configuration before returning the worker to the pool.

```blood examples/ext_host/main.blood#IrDocument,TransformResult,cmd_run
```

## Replace a plug-in safely

A replacement happens in two stages: validate off the hot path, then switch generations and drain active calls.

### Failed replacements keep the working version

The host compiles the candidate, checks imports and exports, opens fresh workers, probes `describe`, checks
dependencies, and verifies that no registered dependent would break — all before touching the active slot.

![The blue Host with its validation shield holds gen 1 active and sends an active IR blueprint call through an open hatch
to codegen v1.0.0 with its gear, which stays live. Below it, a candidate plug-in offering api 99 hits a solid wall with
a red X labeled replace fails and refused. A failed replacement is closed immediately; gen 1 never
stops.](pictures/ext-replace-reject.svg)

If any check fails, the candidate workers close immediately and `gen 1` keeps serving calls without interruption.

### Valid replacements drain active calls while new calls move to v2

Once a candidate passes every check, `SlotToken.commit_replacement` increments the slot generation, closes idle `v1`
workers, and queues the fresh `v2` workers:

![Three chronological lanes inside the blue Host. Lane 1: a developer wearing a headset sends an IR blueprint Call 1 to
codegen v1.0.0 in gen 1, where a clock shows it is in flight. Lane 2: the host swaps to gen 2; a second developer
wearing glasses sends Call 2 to the star-badged upgraded v1.1.0 plug-in which is gen 2 live, while v1.0.0 continues
running Call 1 beside it. Lane 3: Call 1 returns its v1.0.0 result, the sleeping v1.0.0 worker closes, and replace
finishes with the upgraded gen 2 plug-in ready. Active v1 calls finish cleanly while new calls run on v2
immediately.](pictures/ext-replace-drain.svg)

- **New calls switch immediately**: Call 2 receives a `gen 2` worker (`v1.1.0`) right away, even while Call 1 is still
  running on `v1.0.0`.
- **Active calls finish undisturbed**: When Call 1 completes, its release path sees that its worker belongs to an older
  generation, closes that worker, and signals the replacement task when the last old worker finishes.
- **No leaks**: `Registry.replace` returns only after every active worker from the old generation has finished and
  closed.

```blood extensions/host/slot.blood#ExtensionSlot,SlotToken.replace
```

`Registry.replace` wraps `SlotToken.replace` with dependency and dependent-compatibility checks:

```blood extensions/host/registry.blood#Registry.replace
```

## The parts

| File | What it is |
| --- | --- |
| `extensions/host/contract.blood` | `SemVer`, `ContractRange`, `PluginDescriptor`, and `ExtensionError` |
| `extensions/host/sidecar.blood` | JSON, TOML, and YAML sidecar parsers and conflict checks |
| `extensions/host/slot.blood` | `ExtensionSlot` and `SlotToken` for typed calls and generation-drained replacement |
| `extensions/host/registry.blood` | `discover_dir`, topological registration, and dependent-safe `Registry.replace` |
| `extensions/host/host_tests.blood` | Unit and concurrency tests for incompatible plug-ins, sidecars, cycles, and live draining |
| `examples/ext_host/main.blood` | Morphir-inspired CLI (`list`, `run`, `replace`) |
| `examples/ext_host/plugins/` | `z_normalize.wat`, `lint.wat`, and `codegen.wat` |
| `examples/ext_host/candidates/` | `codegen-v1.1.0.wat` (compatible upgrade) and `codegen-bad-contract.wat` (contract 99) |
| `examples/ext_host/check.py` | End-to-end verification script run in CI |

## Try it

1. Create `examples/ext_host/plugins/codegen.config.toml` with `timeout_ms = 500` and run `blood run ext_host.main -- list examples/ext_host/plugins`.
2. Add a second file `examples/ext_host/plugins/codegen.config.yaml` next to it and run `list` again to see conflict detection refuse the ambiguity. Remove both files when done.
3. Read `extensions/host/host_tests.blood` to see how a breaking `normalize` upgrade (`1.2.0` to `2.0.0`) is refused while `codegen` depends on `normalize >= 1.0.0`.

See also [Inspect a plug-in](inspection.md), [Plug-ins and tasks](tasks.md), [Change the contract](versions.md), and [Extism and the Component Model](components.md).
