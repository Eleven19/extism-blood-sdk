# Start a host

This guide makes a program that loads a plug-in and calls it.

You need [Blood](https://github.com/anomalyco/blood) 0.0.28 and `clang` from LLVM 22. [Install](install.md) tells you how
to get them. You also need a plug-in. This guide uses `count_vowels`, one of the
[plug-ins that Extism publishes](https://github.com/extism/plugins). It is written in Rust. The language of a plug-in has no
effect on the host.

## Make the program

```sh
blood new hello
cd hello
blood pkg add github:Eleven19/extism-blood-sdk@v{version} --path core --name extism --caps Fs --allow-ffi
```

`--caps Fs` lets the SDK read the files of plug-ins. `--allow-ffi` is necessary because the package contains a C file and
Wasmtime. The first build downloads Wasmtime.
[How it works](how-it-works.md) tells you what each part does.

## Load the plug-in and call it

Your program and the plug-in cannot see each other. Between them is a wall, and only bytes go through it:

![Your program sends the text "Hello, World!" through a gap in the wall to the plug-in count_vowels. The plug-in sends JSON
back, which starts with "count":3.](pictures/first-call.svg)

Get the plug-in:

```sh
curl -LO https://github.com/extism/plugins/releases/download/v1.1.1/count_vowels.wasm
```

Then replace `main` in `main.blood`:

```blood docs/programs/start.blood#main
```

Run it:

```sh
blood run
```

It prints `{"count":3,"total":3,"vowels":"aeiouAEIOU"}`. If it prints `blood failure`, see [Troubleshooting](troubleshooting.md).

## What each line does

- `provide` gives the program its services. [`extism.Live`](reference.md#live) is the SDK. `std.Log.Null` ignores the log
  messages of the plug-in. [Logging](logging.md) shows them.
- [`Manifest.file`](reference.md#manifestfile) says what to load. A manifest also has the config and the limits.
- [`Plugin.open`](reference.md#pluginopen) compiles the module. The list is empty because this plug-in does not call
  functions of the host.
- `defer` closes the plug-in at the end. Blood refuses a program that forgets this.
- [`Plugin.call_text`](reference.md#plugincall_text) calls the function `count_vowels`. If the plug-in fails, the program gets a
  `CallError`.

## What to read next

Read [Calls and failures](calls.md) to use JSON and to handle errors. If you do not trust the plug-in, read
[Limits](limits.md) before you load it.
