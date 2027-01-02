# Interactive inspector

Inspect WebAssembly modules, Extism manifests and saved inspection reports directly in your browser.
Files stay in memory on your machine. Nothing is uploaded, stored in local storage or executed.

## What runs in the browser

- **Built-in examples.** Start with the ticket example (missing `stamp`), the matched ticket example,
  a linked two-module calculator, or a plain Wasm library.
- **Local `.wasm` modules.** Drop or select one or more core WebAssembly binaries. A bounded scanner
  in a Web Worker reads the type, import, function and export sections without instantiating the guest.
- **Extism JSON manifests.** Select a manifest alongside the local `.wasm` files it references.
  Remote URLs are never fetched. Missing files are reported by module.
- **Saved JSON reports.** Open any schema version 1 report produced by the native CLI, including
  reports from `.wat` files. Imported checks are labeled and kept read-only.
- **Offline HTML and JSON export.** Download a complete standalone HTML report (with embedded CSS,
  no JavaScript and print styles) or a schema version 1 JSON snapshot.

## Verify with Wasmtime on the command line

A browser scan reads core Wasm metadata only. For `.wat` input or full Wasmtime runtime checks,
run the native inspector from the SDK repository:

```sh
blood run inspector.main -- inspect docs/fixtures/ticket.wat
blood run inspector.main -- inspect docs/fixtures/ticket.wat --block stamp --html report.html
blood run inspector.main -- inspect docs/fixtures/ticket.wat --tui
```

See [Inspect a plug-in](inspection.md) for the Blood API (`CompiledPlugin.imported_functions`,
`exported_functions` and `check_compatibility`).
