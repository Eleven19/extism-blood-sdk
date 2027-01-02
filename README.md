# extism-blood-sdk

Run [Extism](https://extism.org) plug-ins in [Blood](https://github.com/anomalyco/blood) programs.

> [!WARNING]
> This package is experimental, and Blood is pre-alpha. The package is pinned to Blood 0.0.30. A later Blood release can
> break it.

An Extism plug-in is a WebAssembly module, written in one of many languages. This SDK loads it, calls its functions, and
gives it config, variables, a log, HTTP and functions of your own. [Wasmtime](https://wasmtime.dev) runs the code. To write a
plug-in in Blood, use [extism-blood-pdk](https://github.com/Eleven19/extism-blood-pdk).

This is a community project. It is not an official Extism or Blood package.

## Start

You need Blood 0.0.30, and `clang` from LLVM 22. The SDK works on Linux x86-64, macOS with an Apple chip, and Windows x86-64.
[Install](docs/install.md) tells you more.

```sh
blood new hello
cd hello
blood pkg add github:Eleven19/extism-blood-sdk@v0.12.0 --path core --name extism --caps Fs --allow-ffi
curl -LO https://github.com/extism/plugins/releases/download/v1.1.1/count_vowels.wasm
```

Replace the text of `main.blood`:

```blood
namespace hello

pub fn main() fails { std.sys.IoError, extism.LoadError, extism.CallError } {
    provide { std.sys.Host, std.Log.Null, extism.Live } {
        let plugin = extism.Plugin.open(extism.Manifest.file("count_vowels.wasm")?, [])?
        defer extism.Plugin.close(move plugin)
        let answer = plugin.call_text("count_vowels", "Hello, World!")?
        std.sys.Stdio.write_out("$answer\n")?
    }
}
```

Then run it with `blood run`. It prints `{"count":3,"total":3,"vowels":"aeiouAEIOU"}`.

## Host functions

A plug-in can call functions of your program. You answer with a closure:

```blood
let plugin = extism.Plugin.open(manifest, [extism.HostFn.block("shout")])?
defer extism.Plugin.close(move plugin)
let output = plugin.call_with("loud", input, { call => std.text.upper(call.text()?) })?
```

The closure can use the services and the variables of your program, and fail with an error type of its own.
[Host functions](docs/host-functions.md) has a complete example.

The closure can also call another plug-in. The [marketplace](docs/marketplace.md) is an application of plug-ins that use each
other, with a guide for each part.

## HTTP

A plug-in cannot send requests until you do three things:

1. Add the second package. The command stops, and prints `Grant` lines. Copy them into `package.blood`, and run the command again:

   ```sh
   blood pkg add github:Eleven19/extism-blood-sdk@v0.12.0 --path http --name extism.http --caps Clock,Fs,Net,Process,Random,Scheduler --allow-ffi
   ```

2. Write `extism.http.Live` in place of `extism.Live`.
3. Allow the server: `manifest.with_allowed_host("example.com")`.

This uses Blood's own HTTP client and TLS. Nobody has audited them, and with `extism.http.Live` you accept that.
[HTTP](docs/http.md) shows how to use AWS-LC or a client of your own.

## Documentation

See the [roadmap](ROADMAP.md) for planned releases and links to their milestones.

Read the guides and the API reference at <https://eleven19.github.io/extism-blood-sdk/>. AI agents start with
[`llms.txt`](https://eleven19.github.io/extism-blood-sdk/llms.txt), which lists each page as Markdown with its complete code.

The site is a Blood program, and makes its pages from [`docs`](docs). To see it on your computer, run `scripts/site.sh`, and
open <http://localhost:8080>.

## What it supports

| Extism feature | Version 0.12.0 |
| --- | --- |
| Calls with bytes, text and JSON | Yes |
| Manifest in Extism's JSON form | Yes, with files, base64 data and optional downloads |
| [Config](docs/manifest.md#config), variables, log | Change, remove or restore settings between calls |
| [Export inspection](docs/calls.md#ask-if-a-function-is-there) | List exports and check signatures before running the guest |
| [Import inspection](docs/inspection.md) | Check host functions, signatures and WASI requirements via API, CLI, TUI, offline HTML or [browser inspector](docs/inspector.md) |
| [Host function context](docs/host-functions.md#time) | Read the plug-in ID and remaining call time |
| [Limits for linked modules](docs/limits.md#limit-the-number-of-resources-and-linked-module-memory) | Limit instances, memories and tables per store, plus configurable Wasm stack (`max_wasm_stack_bytes`) |
| [Host functions](docs/host-functions.md#return-several-values) | Up to 16 results per function |
| HTTP | Yes, with TLS 1.3 and without redirects |
| Limits for time, memory, variables and HTTP answers | Yes |
| [WASI Preview 1](docs/wasi.md) | Off by default. The host can give read or write access to selected folders |
| [WASI arguments and streams](docs/wasi-streams.md) | Supply arguments, environment variables and input bytes. Capture standard output and standard error separately |
| [Reset a plug-in](docs/calls.md#reset-a-plug-in) | Clear guest memory and variables. Keep the configuration and plug-in ID |
| [Linked modules and downloads](docs/manifest.md#more-than-one-module) | Yes, with a separate list of download hosts |
| [Fuel](docs/limits.md#fuel) and [cancellation](docs/tasks.md#stop-a-call) | Yes |
| Compile once and open many instances | Yes, with `CompiledPlugin` |
| [Plug-in pools](docs/tasks.md#limit-concurrent-requests-with-a-pool) | Limit concurrent requests and reset each guest after use |
| [Pool waits and statistics](docs/tasks.md#wait-for-a-worker) | Set a wait limit, cancel a wait and count busy workers and waiting requests |
| [Call monitoring](docs/observability.md) | Read totals for each plug-in and send optional events and spans to `std.Log` |
| [Call measurements](docs/tasks.md#measure-a-call) | Get the plug-in ID, elapsed time, fuel use and size of the exported main memory |
| [Engine settings](docs/tasks.md#keep-compiled-code-between-runs) | Cache compiled code on disk, select an optimization level and control parallel compilation |
| [Cache directory](docs/tasks.md#give-the-host-a-directory) | Select a directory without a TOML file |
| [Profiling and debugging](docs/diagnostics.md) | Sample guest calls, inspect Wasm stack traces and generate native debug information |
| Haskell | Calls `hs_init(0, 0)` after reactor initialization |

[Differences from the Rust SDK](docs/differences.md) has the complete list.

## Develop

See [Host performance](docs/performance.md) for the native results and instructions to check a change.

```sh
blood check && blood lint && blood test
blood test --asan                            # Linux and macOS
blood test --tsan                            # Linux and macOS
python3 examples/wasi/check.py               # runs the WASI command and reactor
python3 scripts/check_cache.py               # opens one new cache from two processes
blood run --release host_bench.main          # compares ways to run a plug-in
python3 benchmarks/run.py                    # records timings and allocation counts
scripts/acceptance.sh                        # compares with other Extism hosts
scripts/readme_test.sh                       # follows this README in an empty folder
cd site && blood check && blood lint && blood test
```

`acceptance.sh` compares Blood, Rust, C, Go, AssemblyScript, JavaScript, Python and Haskell plug-ins in this SDK,
the Extism CLI and [libextism](https://github.com/extism/extism/releases). Set `LIBEXTISM` to the folder that has
`extism.h` and the library. Outside CI, the script skips comparisons with hosts or compilers that are not installed.
See [Plug-in languages](docs/languages.md) for the pinned versions and compatibility table.

The script downloads the pinned [Rust plug-ins](https://github.com/extism/plugins/releases/tag/v1.1.1), the
[C PDK header](https://github.com/extism/c-pdk/tree/v1.1.0), and the `extism-js`, `extism-py` and Binaryen tools.
It checks every SHA-256 value before use. It builds the [C plug-ins](scripts/c_guest.c) with the same Clang and
`wasm-ld` that Blood uses, and compiles the Go, AssemblyScript, JavaScript and Python fixtures from `scripts/guests/`.

The Rust plug-in counts the two letters `o` in `Hello, World!`. Two calls to one open plug-in give running totals
of 2 and 4. Two requests on the same pool worker give 2 and 2 because the pool clears the variables after each request.

To add a page to the site, write `docs/NAME.md`, and add it to `sections` in [`site/pages.blood`](site/pages.blood). A code block
that starts with ```` ```blood docs/snippets/calls.blood#best ```` takes its code from that file, so the tests compile it. The build
stops if a link goes nowhere.

To add a picture, write `docs/pictures/NAME.svg`, and put `![DESCRIPTION](pictures/NAME.svg)` into a paragraph of its own. The
description is all that a screen reader and an agent get, so say what occurs in the picture. The characters are in
[`cast.svg`](docs/pictures/cast.svg), and the colors are classes in [`style.css`](site/static/style.css). Red is what a plug-in
asks, and blue is what the host answers. The build stops if a picture has a color of its own, is wider than 600, or is on no
page.

## License

[Apache-2.0](LICENSE). The programs that you build contain Wasmtime and Extism's kernel. Their licenses are in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
