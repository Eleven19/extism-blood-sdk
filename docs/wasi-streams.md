# Run a WASI reactor

Ada and Ben have their [boarding passes](wasi.md). At gate 7, a **reactor** reads one name each time the
host calls `board`. It remembers its position in the input. Reset it and Ada is first in line again.

![The host sends Ada and Ben to gate 7 in that order. The first call reads Ada. The second reads Ben.
After a reset the next call reads Ada again.](pictures/wasi-gate.svg)

## Try it

This guide uses the development version of the SDK. Version 0.2.0 runs the boarding pass command but does
not have the stream and reset functions. From the root of this checkout, run these commands with Blood 0.0.28.

```sh
blood build wasi_capture.main -o dist/wasi_capture
dist/wasi_capture
```

The host combines two separate streams and prints three lines.

```text
[GATE=7] Board Ada
[GATE=7] Board Ben
[GATE=7] Board Ada
```

## Command or reactor

| | Boarding pass command | Gate reactor |
| --- | --- | --- |
| What the host calls | `_start` | `board` |
| What the SDK does first | Starts the command in a fresh instance on each run | Calls `_initialize` once when the instance starts |
| What the next call reads | Input from the beginning | The next bytes, unless the instance ended |

The guest in `examples/wasi/gate.wat` uses the text format of WebAssembly. The SDK loads it directly.
The guest expects exactly one argument and one environment variable. Each name must take four bytes,
including the newline. This simple format lets you see how one call affects the next.

## Give the guest its inputs

```blood examples/wasi/capture/main.blood
```

- [`with_wasi_args`](reference.md#manifestwith_wasi_args) sets the full argument list. The reactor reads
  `Board` at index 0. If a command expects a program name at index 0, supply it yourself.
- [`with_wasi_env`](reference.md#manifestwith_wasi_env) sets one variable. Here the guest sees only `GATE=7`.
  A second value for the same name replaces the first. Use a nonempty name without `=`. Arguments, names and
  values must not contain a zero byte.
- [`with_wasi_stdin`](reference.md#manifestwith_wasi_stdin) supplies bytes. Zero bytes are valid here.
  The empty array in `gate.call("board", [])` is the Extism input. It has no effect on the WASI input.

Each of these functions enables WASI. None copies the host's environment, argument list or keyboard input.
Check any folder mappings before you enable WASI. Use [`has_wasi()`](reference.md#pluginhas_wasi) to check
whether an open plug-in has WASI enabled.

## Read the two output streams

The first call writes `Board Ada` and a newline to standard output. It writes `GATE=7` to standard error.
The host reads both with [`wasi_output()`](reference.md#pluginwasi_output). The guest returns no Extism data.

| Setting | Destination |
| --- | --- |
| `with_wasi()` alone | Discard both streams |
| `with_wasi_output()` | Send both streams to the host's standard streams |
| `with_wasi_capture()` | Keep up to 1 MiB per stream for the last call |
| `with_wasi_capture_limit(128)` | Keep the first 128 bytes of each stream for the last call |

If you set both a capture mode and terminal output with these functions, the last setting wins.
Each call starts with empty buffers. Read them before the next call, even if the guest failed.
When a buffer fills up, the guest can continue to write. The host discards excess bytes and sets
`stdout_truncated` or `stderr_truncated`. Check both flags before you parse a message.

## Start over

The third call follows [`reset()`](calls.md#reset-a-plug-in). The SDK starts a new instance, runs
`_initialize` and supplies the original input again. A trap also ends an instance. An explicit reset
clears the Extism variables as well. Neither operation changes the plug-in ID.

## Give two folders different permissions

For a guest that reads passenger lists and saves tickets, keep the inputs and outputs separate.
Use two distinct host folders. Give the guest write access only to the output folder.

```blood docs/snippets/manifest.blood#ticket_folders
```

The guest should find the descriptors for `/names` and `/tickets` by name. The order of the mappings
can change. See [the file operations](wasi.md#the-file-operations).
