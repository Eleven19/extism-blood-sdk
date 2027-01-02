# Inspect Wasm modules and Extism plug-ins

Design proposal, 1 January 2027

## The first task

A developer has a plug-in that will not load. Which module needs a function? Which module
or host should supply it? Do the types match? Let the developer answer these questions
without running the plug-in or uploading its files.

Use one inspection report in three places. A build can check it on the command line.
A developer can explore it in a terminal. A reader can try the same example on the
documentation site, then open local files in the browser. Anyone can open a standalone
HTML report offline, including people who do not have Blood or the plug-in.

## Start with the ticket example

Use `extism-blood` as the proposed executable name. Keep the existing guide command
`blood run programs.inspect.main -- FILE` working during the change.

```sh
extism-blood inspect docs/fixtures/ticket.wat
extism-blood inspect docs/fixtures/ticket.wat --block stamp --json
extism-blood inspect calculator.json --tui
extism-blood inspect library.wasm --mode wasm
extism-blood inspect calculator.json --html calculator.html
extism-blood inspect calculator.json --json --html calculator.html > calculator.report.json
extism-blood inspect --from-report calculator.report.json --html review.html
```

The first command finds a missing import in `main`. Select it in the TUI or on the
site to see what the host must supply.

```text
Ticket                1 module      2 imports      1 export      1 issue

Modules      Imports                              Details
> main       ! extism:host/user  stamp            Missing host function
             ✓ extism:host/env   input_offset     Required by main
                                                  (i64) -> (i64)
             Exports                              Declare a block function
               check  () -> (i32)                 only if the contract uses
                                                  Extism memory offsets.

  / Search    Tab Change pane    Enter Follow    Esc Back    ? Help    q Quit
```

Add the `stamp` block declaration. The issue clears. The module bytes and the selection
stay the same. A signature alone cannot distinguish a numeric `i64` from a block offset.
Treat a block declaration as a host choice. Never infer one from its signature.

## Keep the analysis separate from the interface

| Part | Responsibility |
| --- | --- |
| Portable Blood package | Describe modules, types, links, host declarations and findings. Build a versioned report. Filter it and follow links by ID. No filesystem, terminal, network or Wasmtime dependency |
| Native adapter | Read selected files, handle WAT and use the SDK's Wasmtime checks. Convert the result to the portable types. Own the compiled plug-in for the inspection session |
| HTML renderer | Turn the portable report into one UTF-8 document. Use the same renderer on native systems and in the site worker |
| CLI | Parse arguments, write text, JSON or HTML and set the exit code |
| TUI | Use Blood's `tui` and `terminal` packages. Keep focus, search, selection and navigation history in the terminal application |
| Site | Run the portable inspector in a Web Worker. Use the site's HTML, styles and theme controls to present the result |

Keep these packages optional. A program that uses `extism` needs no terminal dependency.
The static site build must work without the native SDK. Keep the original sample as a
thin client once the CLI can produce the same results.

### Read the input

- Treat a core Wasm file as one module. An Extism JSON manifest can describe several
  modules. Show the declared names and the main role separately. Preserve manifest order.
  Follow the SDK's main selection rule. Use `main` if present, otherwise the last module.
  An unnamed entry defaults to `main`. Reject duplicate names.
- In automatic mode, a manifest or Extism import selects Extism checks. For a plain
  module, show the Wasm interface. A host import in a library is a requirement.
  It becomes an error only when the user asks for a host check. Allow an explicit
  `--mode wasm` or `--mode extism` for ambiguous cases such as a plug-in with no imports.
- Load embedded base64 data and explicitly selected local files. For native manifest
  paths, use the manifest directory as the root. Reject absolute paths and escapes,
  including links and Windows junctions. If containment cannot be verified, require
  explicit file selection. In the browser, match only files the user selected.
  Ask for a mapping when two files have the same name. Never fetch a manifest URL.
- Check declared hashes before analysis. Show missing files and blocked URLs by
  module. Keep the available modules visible. Mark the result incomplete. Do not
  pass an untrusted manifest directly to the SDK's filesystem loader.
- Limit total input bytes, decoded bytes, module counts, section lengths, names and
  report size before allocating. Support cancellation. Reject malformed lengths and
  truncated data with a module and byte offset. Identify unsupported components
  explicitly. Do not interpret a component as a core module.

### Produce the same report

Use the existing `CompiledPlugin.imported_functions`, `exported_functions` and
`check_compatibility` for the first native version. They cover function imports,
main entry points and host checks. They do not give a complete list of each
dependency's exports or the details of all resource imports.

For the full module view, add a bounded reader for core Wasm metadata in the portable
package. Read the type, import, function and export sections and the resource types
needed to resolve indices. Skip code and data payloads. Count imported functions before
local functions in the function index space. Keep each resource index space separate.
Do not claim full validation from a metadata scan. Compare the reader's results with
Wasmtime on native builds before enabling direct file inspection on the site.

Build the portable package for `wasm32-unknown-unknown`. The worker runs the trusted
inspector binary. Treat the selected guest as bytes only. Never instantiate the guest.
Use the native adapter for WAT until a browser converter passes the same tests.
Offer JSON report import on the site from the first version, including for WAT users.

| Report field | Meaning |
| --- | --- |
| `schemaVersion` | Start at 1. Reject unknown major versions. Ignore unknown optional fields |
| `mode`, `checks` | Show the selected mode and which checks ran. Distinguish metadata, host declarations and native validation |
| `modules[]` | Stable ID based on input order, declared name, main role, size, imports and exports |
| `imports[]` | Within each module, retain declaration order, namespace, item name, kind, type and provider reference if known |
| `exports[]` | Within each module, retain name, kind, index, type and Extism entry point status where applicable |
| `findings[]` | Code, affected module and import IDs, expected and supplied types when known, and any required follow-up |

Use module ID plus import ordinal to identify an import. Two imports can have the same
name. Keep the source module separate from the namespace it requests. For example,
follow `main` → `math.add` → the export in `math`, then return to the same row.
Show all consumers of an export. Stop navigation cycles with a visited set.

Retain `Missing`, `WrongSignature`, `WasiDisabled` and `Deferred` from the SDK.
Use a separate status for checks that did not run. A browser scan can describe a
WASI requirement without providing WASI. When a check requires Wasmtime, offer
the native command. Never display a successful runtime check based on metadata alone.

Separate facts about the module from the selected host declarations. On native
systems, repeat the SDK check if the user changes declarations. Reuse the compiled
code during that session and close it on replacement or exit. For an imported report,
label the original checks and keep any local changes separate from them.

### Present the results

- **CLI**. Preserve repeatable `--block NAME` and `--wasi`. They declare capabilities
  for comparison only. Send one JSON document to stdout with `--json`. Keep terminal
  formatting out of it. Return 0 for a complete requested inspection, 1 for unresolved
  requirements in a requested check, and 2 for bad input, incomplete files or unsupported
  inspection. Reject `--json` with `--tui`. Never enter the TUI implicitly in a pipeline.
- **TUI**. Select a module, filter imports or exports, follow a provider and jump to
  the next issue. In a narrow window, show one pane at a time. Use text labels in
  addition to color. Escape control sequences in all names. Restore terminal state
  after cancellation and errors. Offer **Export report** with HTML and JSON choices.
- **Site**. Add an Inspector page beside the inspection guide. Start with the ticket
  example and a file picker. Use a keyboard-accessible module list, detail panel and
  issue links. Respect Light, Dark and System. Load the worker only on this page.
  Keep files and reports in memory. Do not send them to a server, telemetry or local
  storage. Provide a clear action and HTML and JSON downloads. Use text nodes for names and
  messages. Treat imported reports as untrusted data.

Exclude module bytes, absolute paths, config values, headers, environment variables and
WASI directory mappings from exported reports. Warn users that module and function
names can still identify their project.

### Share a standalone HTML report

Use JSON to exchange data between tools. Use HTML to share a readable snapshot with a
reviewer or attach it to a CI run. Render the full report from the same sanitized data
in all three interfaces. A search or a collapsed pane must never hide findings in the export.

1. Start with the file name, inspection mode, overall result and counts for modules,
   imports, exports and findings. Show which checks ran, which were skipped and why.
   Distinguish an incomplete inspection from a successful check.
2. List findings first. Link each one to its import. Show the requested and supplied
   signatures, the provider if known and the next step.
3. Add a module index and one section per module. Link imports to their providers and
   exports to their consumers. Include resource types and WASI requirements where known.
4. Include the inspector version, report schema version and selected host declarations.
   Label imported results and preserve their original check status. Never imply that the
   guest ran or that a reviewer can trust the origin of an imported report.

**Command behavior**

- `--html FILE` writes a separate file. Keep the usual text summary on stdout unless
  `--json` selects JSON. Run the inspection once even when producing both formats.
  `--html -` writes only HTML to stdout. Reject it with `--json`. Send diagnostics to stderr.
- `--from-report FILE` reads a saved JSON report. Validate its size and schema before
  rendering. Do not resolve module paths, repeat checks or accept new host declarations.
  HTML is an output format only.
- Write the report before returning 1 for unresolved imports. CI can then keep the
  artifact on failure. For incomplete inspections, mark any available report incomplete
  and return 2. On a write failure, return 2 and preserve the previous file. Refuse
  output paths that refer to an input file.

**Offline use**

Embed fixed CSS and use system fonts, semantic headings, tables and internal links.
Follow the system color scheme, support narrow screens and print all findings on a
light background. Use the site's colors and text labels. Require no JavaScript,
external assets, network requests or local server.

Escape every value as text. Generate fragment IDs from numeric positions. Never use
names from the guest as HTML, style rules, paths or links. Exclude raw diagnostics
that contain private paths or credentials. Restrict the document to its inline styles
with a content security policy. The file must remain usable when opened from disk.

## Delivery and tests

1. **CLI and report**. Freeze example reports for the ticket with and without `stamp`,
   a plain library and a linked calculator. Verify deterministic JSON, exit codes,
   duplicate names, wrong signatures and unavailable files. Include a guest whose
   start function traps. Inspection must succeed without running it. Generate HTML
   from each fixture and its saved JSON. Compare findings and links. Check offline
   use, print layout, escaped names, redaction, conflicting stdout options, failed
   writes and the report produced on exit 1.
2. **Interactive views**. Open the same reports in a Blood TUI and on the static site.
   Test the same selection and search sequences in each. Check terminal resizing,
   keyboard use, the three themes, unsafe names and reports with unknown versions.
   Export the same report from each view and compare it with the CLI output.
3. **Local browser inspection**. Build the portable reader for native and Wasm targets.
   Compare module facts on the same fixtures. Test malformed data, unsupported types,
   memory limits, cancellation and linked resources. Verify that opening a file makes
   no requests with user data. Test the site under its GitHub Pages base path.

The first milestone delivers JSON for both interactive views and standalone HTML
for reviewers. This also gives the planned extension host a way to explain
why a candidate plug-in failed its checks.
