# Install

The SDK works on Linux x86-64, macOS with an Apple chip, and Windows x86-64.

## Select Blood

Use [Blood 0.0.30](https://github.com/anomalyco/blood/releases/tag/v0.0.30). The SDK workspace and the documentation
site select this version automatically when you have it installed. To use the same version in your program,
set `toolchain: "0.0.30"` in your workspace or in the root `package.blood` for a single package.
If you change the toolchain of an existing project, run `blood pkg lock` and check the changes in `package.lock`.

## Install LLVM

Blood needs `clang`. This project tests with the one from LLVM 22.

On macOS, with Homebrew:

```sh
brew install llvm@22
export BLOOD_CC="$(brew --prefix llvm@22)/bin/clang"
```

On Ubuntu 26.04:

```sh
sudo apt install clang-22
export BLOOD_CC=/usr/bin/clang-22
```

On Windows, install LLVM and the Windows SDK, and put `clang` on `PATH`:

```powershell
winget install LLVM.LLVM
```

Run `blood` from PowerShell or Command Prompt on Windows. Blood uses Windows `tar.exe` (`bsdtar`) to unpack archives, and
Git Bash puts GNU `tar` ahead of it on `PATH`.

To write plug-ins in Blood you also need `wasm-ld`. See the
[guide of the PDK](https://eleven19.github.io/extism-blood-pdk/build/).

## Add the package

```sh
blood pkg add github:Eleven19/extism-blood-sdk@v{version} --path core --name extism --caps Fs --allow-ffi
```

The repository has two packages, so `--path` selects the folder:

| Folder | Package | Use |
| --- | --- | --- |
| `core` | `extism` | Load plug-ins and call them |
| `http` | `extism.http` | Let plug-ins send HTTP requests, with [one more command](http.md#turn-it-on) |

## What it downloads

The first build downloads Wasmtime 48.0.12, and Blood checks its SHA-256:

- On Linux and macOS, it gets a repacked `.tar.gz` from the releases of this project, 12 to 14 MB. The files are those of the
  official release, in a format that Blood can read. The script
  [`repack_wasmtime.sh`](https://github.com/Eleven19/extism-blood-sdk/blob/main/scripts/repack_wasmtime.sh) makes them, and
  you can run it to get the same bytes.
- On Windows, it gets the official `.zip` from Wasmtime directly, 28 MB.

Wasmtime becomes a part of your program. Nobody has to install it. A program with the SDK is about 12 MB on Linux and macOS
when you remove its symbols with `strip`, and about 14 MB on Windows.
