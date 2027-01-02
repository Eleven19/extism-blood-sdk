# Inspect a plug-in

Your ticket plug-in exports `check`. It also needs a host function called `stamp`.
Can your host supply the right function? Use SDK version 0.9.0 or later to check before you start the guest.
You can also explore the same example in the [interactive browser inspector](inspector.md) without uploading files.

![A ticket plug-in needs stamp. The host offers stamp. The checker compares the name and the i64 input and result without stamping a ticket.](pictures/inspection.svg)

## Find a missing function

Run this command from the SDK repository root. The example reads a Wasm text file.
You can also give it a local `.wasm` binary.

```sh
blood run programs.inspect.main -- docs/fixtures/ticket.wat
```

```text
import "main" needs "extism:host/user" "stamp" (i64) -> (i64)
import "main" needs "extism:host/env" "input_offset" () -> (i64)
export "check"  callable
"main" needs "extism:host/user" "stamp"  missing import
```

The Extism kernel supplies `input_offset`. The first command exits with code 1 because the host
did not declare `stamp`. Try again with a [block function](host-functions.md).

```sh
blood run programs.inspect.main -- docs/fixtures/ticket.wat --block stamp
```

The last line now says `All imports matched.` A block travels as an `i64` offset in Extism memory.
The signature alone cannot tell you whether an `i64` is an offset or a number. Check the plug-in contract.

## Check your own file

Repeat `--block NAME` for each block function in `extism:host/user`. Add `--wasi` to check
against WASI Preview 1. The tool supplies declarations only. It does not run callbacks, open WASI
folders or execute guest start functions.

| Exit code | Meaning |
| --- | --- |
| 0 | All imports matched. Check the export list for the entry point you want |
| 1 | At least one import failed or needs a later check |
| 2 | The command, file or host declarations were invalid |

## Check a host in Blood

Use [`CompiledPlugin.imported_functions()`](reference.md#compiledpluginimported_functions) to see each
function in dependency order, then the functions of `main`. The `source` field identifies the module
that needs the function. The `module` field gives the namespace that supplies it.
An [open plug-in](reference.md#pluginimported_functions) gives the same list.

Pass the same host declarations to [`check_compatibility`](reference.md#compiledplugincheck_compatibility)
and `instantiate`. In Blood, you can also declare custom namespaces, numeric types and multiple results.
Provide linked modules in the [manifest](manifest.md#more-than-one-module).

```blood docs/snippets/inspection.blood#check_ticket
```

The example returns the report so that the caller can show all issues together.
If the report is empty, the caller can open an instance with the same `HostFn.block("stamp")` declaration.
Use [`call_with`](host-functions.md) to provide the code that stamps each ticket.

The checker returns an [issue](reference.md#importissue) for each unresolved import.
Correct the declarations and check the same compiled plug-in again.

| Problem | What to do |
| --- | --- |
| `Missing` | Check the namespace, name and kind of the import. Supply the host function or linked module |
| `WrongSignature` | Compare the expected and provided parameters and results in order |
| `WasiDisabled` | Decide whether the host should [enable WASI](wasi.md) |
| `Deferred` | Wasmtime needs to check a linked memory, table, global or complex reference later |

An invalid host declaration, such as a duplicate name in one namespace, gives `LoadError.Invalid`.
A successful import check does not guarantee that the plug-in will start or that its data is valid.
Check [callable exports](calls.md#ask-if-a-function-is-there) and handle load and call errors.
