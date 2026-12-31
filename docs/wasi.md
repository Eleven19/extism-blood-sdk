# Run a WASI command in Blood

Ada needs a boarding pass. You will build a Blood command that reads her name from `name.txt`, prints a pass and
tries to save it as `pass.txt`. Then you will run the **same Wasm file three times**. Only the host's permission to
use a folder changes.

![Ada and Ben wait on the pier with their luggage. At the boarding pass counter, the blue host and the red guest
have made a ticket with Ada’s name. The counter slot is marked pass.txt.](pictures/wasi-dock.svg)

WASI is the WebAssembly System Interface. A **guest** is the Wasm program. The **host** runs it and supplies the
system functions it can use. This guide uses WASI Preview 1 and a command with an entry point called `_start`.

## Build the two programs

Use the [tools for this SDK](install.md), including Blood 0.0.28, Clang and `wasm-ld`. The example uses the SDK in
this repository. For your own host, use version 0.2.0 or later of the SDK.

If you do not have the repository, get it first.

```sh
git clone https://github.com/Eleven19/extism-blood-sdk.git
cd extism-blood-sdk
```

Run both build commands from the root of the repository. They work in PowerShell, Linux and macOS.

```sh
blood build wasi_guest.main --target wasm32-wasip1 -o dist/wasi_guest.wasm
blood build wasi_host.main -o dist/wasi_host
```

The first command builds a Wasm file. The second builds a program for your machine. On Windows the executable
is `dist/wasi_host.exe`. You can use `dist/wasi_host` in PowerShell.

![Blood builds wasi_guest.main and files.c for wasm32-wasip1 to make wasi_guest.wasm. It builds wasi_host.main
with the SDK for your machine. At run time, wasi_host loads the Wasm file.](pictures/wasi-build.svg)

## Prepare a folder

Use a new folder that contains only the test file. In PowerShell, run these commands.

```powershell
New-Item -ItemType Directory -Path dist/dock
Set-Content -LiteralPath dist/dock/name.txt -Value Ada -Encoding ascii
```

On Linux and macOS, use these commands.

```sh
mkdir dist/dock
printf 'Ada\n' > dist/dock/name.txt
```

Keep this folder for all three runs. Watch what the guest can do each time you change the permissions.

![The same guest runs with three different permissions. A locked wall keeps the guest from reading the name. With read
access, the name goes through the wall and the guest cannot save a pass. With write access too, the pass goes back
through the wall to the folder.](pictures/wasi-access.svg)

## Run without a folder

```sh
dist/wasi_host dist/wasi_guest.wasm
```

The guest writes this message to standard error.

```text
Cannot read a name of 1 to 64 bytes from name.txt
```

The host enabled WASI, but gave the guest no folder. Even if you run the host from the folder that contains
`name.txt`, the guest cannot read it.

## Give read access

```sh
dist/wasi_host dist/wasi_guest.wasm ro:dist/dock
```

The host makes `dist/dock` available to the guest as `/dock`. The prefix `ro:` on the **host path** permits reads only.
You should see these two lines.

```text
Boarding pass for Ada
Could not create pass.txt
```

The guest can now read the name. It prints the pass to standard output, then reports the failed write on standard
error. Check the folder. It still contains only `name.txt`.

![The blue host calls _start on the red guest. The guest writes the boarding pass to standard output and a message
about the failed write to standard error. Both go to the terminal. The host gets an empty result from the call.](pictures/wasi-command.svg)

## Give write access

Remove `ro:` and run the command again.

```sh
dist/wasi_host dist/wasi_guest.wasm dist/dock
```

This time the guest prints the pass and creates `dist/dock/pass.txt`. Read the file with
`Get-Content dist/dock/pass.txt` in PowerShell or `cat dist/dock/pass.txt` on Linux and macOS.

```text
Boarding pass for Ada
```

Change the name in `name.txt` to `Ben` and run the last command again. You get Ben's pass on the screen, but
Ada's pass stays in the file. The guest asks to create a **new** file. It reports the same error if the file
already exists or if the folder is read-only.

![Ben is next in line. The guest reads Ben from name.txt and prints his boarding pass. It cannot create pass.txt
again, so the file still contains Ada’s pass.](pictures/wasi-second-pass.svg)

## How the host sets the permissions

```blood examples/wasi/host/main.blood
```

- [`with_wasi_output()`](reference.md#manifestwith_wasi_output) enables WASI and connects the guest's standard
  output and standard error to those of your host. Use [`with_wasi()`](reference.md#manifestwith_wasi) instead
  to discard both streams. Neither option gives the guest your arguments, environment or standard input.
- [`with_allowed_path`](reference.md#manifestwith_allowed_path) takes the host folder first and the guest name
  second. The host opens the folder before the guest runs. WASI calls this a *preopened directory*.
- `call("_start", [])` starts the command. The empty input and the result of this call are Extism data.
  They are separate from the WASI streams. A command that writes only to the terminal returns no Extism output.
- The guest handles a failed file operation by printing a message. It finishes normally. A WASI command that exits
  with a nonzero code gives the host `CallError.Plugin`. The next call starts a fresh instance.

The host uses the local `extism` package. The dependency in its package file permits the SDK to use native code.

```blood examples/wasi/host/package.blood
```

## How the guest makes a pass

```blood examples/wasi/guest/main.blood
```

Blood supplies `std.sys.Stdio` on `wasm32-wasip1`. In Blood 0.0.28, the file service is unavailable on this target.
The guest uses a small C file for two operations, reading the name and saving a new pass. Blood compiles it into
the Wasm file. It runs with the same permissions as the rest of the guest.

The guest reads up to 65 bytes so that it can detect input longer than 64 bytes. The limit includes the line
ending. The guest removes spaces and line endings at the ends of the name before it prints the pass.

```blood examples/wasi/guest/package.blood
```

## Keep the guest inside its folder

The host and guest use two names for the same folder. When the guest opens `name.txt` in `/dock`, it reads
`dist/dock/name.txt` on your machine. There is only one copy of the file.

![The host opens dist/dock and gives the guest access under the name /dock. In this example the guest uses
descriptor 3 to read name.txt and create pass.txt. Other folders on the host stay out of reach.](pictures/wasi-folder.svg)

The example takes a folder from the person who runs the host. In a server, select the folder in trusted host
code. A [manifest](manifest.md#wasi) can contain `allowed_paths`. Check every entry before you enable WASI.

- Give read access first. A writable folder lets a guest change or delete other files there. The example's
  refusal to replace a pass is a choice in the guest code. Another guest can make a different choice.
- Give the guest a separate folder for its work. Keep secrets out of that folder. Wasmtime opens real folders
  even when the host uses `std.sys.MemFs`.
- Connect the terminal only to a guest whose output you trust. Use [limits](limits.md) for time, fuel and memory.
  A timeout cannot stop a blocking file operation until it returns.

## Check the example

Run `python3 examples/wasi/check.py` from the repository root. On Windows you can use `python` in place of
`python3`. The check builds both programs and uses a temporary folder. It checks the two streams separately,
the saved bytes and the existing pass. CI runs the same check on Linux, macOS and Windows.

If the host reports a missing import from `wasi_snapshot_preview1`, check that you enabled WASI before
`Plugin.open`. To exchange input and output with a named Extism function instead of running a command,
see [A plug-in and its host](pair.md).

## The file operations

The guest imports four functions from `wasi_snapshot_preview1`. Descriptors 0, 1 and 2 are for the standard
streams. This example gives the guest at most one folder, so it uses descriptor 3 for `/dock`.
The names in `open_at` are relative to that folder. For a guest with several folders, use
`fd_prestat_get` and `fd_prestat_dir_name` to find the correct descriptor by name.

```c examples/wasi/guest/files.c
```

## Next step

At the gate, [run a WASI reactor](wasi-streams.md) to board two passengers with one instance.
