# Inspect Wasm files

This local prototype uses Blood 0.0.30 and the SDK's native toolchain.
Run the following commands in the repository root.

```sh
blood run inspector.main -- inspect docs/fixtures/ticket.wat --html ticket.html
blood run inspector.main -- inspect docs/fixtures/ticket.wat --block stamp --json
blood run inspector.main -- inspect docs/fixtures/ticket.wat --tui
```

The first command writes an offline HTML report and returns 1 because the host
has no `stamp` declaration. The second command checks the same file with the
declaration and returns 0. The third opens the interactive terminal inspector.
None of these commands start the guest.

## Interactive terminal inspector

Pass `--tui` to explore modules, imports, exports and compatibility issues in a
terminal. You can also open a saved JSON report with `--from-report FILE --tui`.
The TUI refuses to start when stdout is not a terminal or when combined with
`--json` or `--html -`.

| Key | Action |
| --- | --- |
| `Tab`, `1`/`2`/`3` | Switch between Modules, Imports & Exports, and Details |
| `Up`/`Down`, `j`/`k` | Move selection |
| `/` | Filter imports and exports (`Esc` clears the filter) |
| `Enter` / `Esc` | Follow an import provider or export consumer / go back |
| `n` / `N` | Jump to the next or previous finding |
| `b` / `w` | Toggle `--block` for the selected host import or toggle WASI Preview 1 (native sessions) |
| `e` | Export the full report as standalone HTML or JSON |
| `?` / `q` | Toggle help / quit and restore the terminal |

## Save and reuse a report

```sh
blood run inspector.main -- inspect docs/fixtures/ticket.wat --block stamp --json --html ticket.html > ticket.json
blood run inspector.main -- inspect --from-report ticket.json --html review.html
```

The CLI writes the complete snapshot to stdout with `--json`. With `--html FILE` it
also writes a standalone document. Use `--html -` alone for HTML on stdout.
An imported JSON report gives the original results. No native checks run again.
Review names before sharing a report. Imported findings can contain untrusted text.

## Choose the checks

The default mode selects Extism when it sees an Extism function import, a linked
module, `--wasi` or `--block NAME`. Use `--mode extism` to request host checks
for a module with no Extism imports. Use `--mode wasm` for a function inventory.
Add `--wasi` to declare WASI Preview 1. Repeat `--block NAME` for each block
function in `extism:host/user`.

Give linked modules explicitly in dependency order. For example, if the main module
imports a function from `math`, use the following command.

```sh
blood run inspector.main -- inspect main.wasm --module math math.wasm
```

The tool accepts binary Wasm and WAT. It reads at most 128 modules with a combined
size of 50 MiB or one saved JSON report of at most 8 MiB. It does not load manifests
or download dependencies. It reports function imports for all modules and export
counts and entry point status for functions in the main module. A successful check
does not guarantee that guest initialization will succeed.

Exit codes are 0 for a complete inspection without findings, 1 for unresolved
imports and 2 for a command, file or validation error.

Run `python3 inspector/check.py` for the end-to-end checks. On Windows use `python`.
