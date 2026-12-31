# How it works

Wasm code cannot reach anything outside its own memory. It has only the functions that its host gives it. Extism is an
agreement about those functions, and this package is the host side of that agreement.

## The parts

| Part | What it does |
| --- | --- |
| Your program | Opens plug-ins, calls them, and answers their functions |
| `extism`, in Blood | Reads the manifest, and keeps the config, the variables and the limits |
| `shim.c` | Moves bytes and turns between Blood and Wasmtime |
| Wasmtime | Compiles the plug-in and runs it |
| Extism's kernel | A small Wasm module that manages the blocks of memory, as in other Extism hosts |

## One call

Each plug-in has one worker thread. Your program and the worker take turns, and only one of them runs:

1. Your program calls [`Plugin.call`](reference.md#plugincall), and waits.
2. The worker copies the input into the kernel's memory, and starts the plug-in.
3. The plug-in calls a function of its host, such as `config_get` or your own `shout`. The worker copies the arguments and
   waits.
4. Your program continues, and finds the answer with ordinary Blood code.
5. The worker writes the answer into a new block, and the plug-in continues.
6. At the end, your program gets the output or the failure.

![Two lanes across six numbered steps, with no wall: your program on top and the worker thread below. In step 1 your program
calls and sleeps while the worker wakes up in step 2 and runs the plug-in. In step 3 the plug-in asks the host and the worker
sleeps. In step 4 your program runs the closure, then sleeps in step 5 while the worker finishes. In step 6 your program wakes
up with the result.](pictures/turns.svg)

This is why a [host function](host-functions.md) can be a closure. Blood cannot give services to a function that C calls. With
turns, C never calls Blood.

The change of turns costs about 20 µs for each call of the host. A plug-in that calls the host a million times for one
input is slow in this SDK.

## Blocks

A plug-in and its host cannot read the memory of each other. All data goes through blocks in the memory of the kernel. The
SDK copies the bytes and frees the blocks, so you see only text, bytes and numbers.

## After a failure

If a plug-in stops in the middle of its work, its memory can be wrong. The SDK does not use that instance again. The next call
makes a new one from the compiled module, and keeps the config and the variables. See
[After a failure](calls.md#after-a-failure).

## Why there is a C file

Wasmtime has a C API, and Blood can call C. But the API uses callbacks, unions and pointers that Blood cannot check. The file
[`shim.c`](https://github.com/Eleven19/extism-blood-sdk/blob/main/core/shim.c) keeps all of that in one place, and gives Blood
a small set of functions. This is why the packages need `--allow-ffi`.

The tests run this file with Clang's address and thread sanitizers, and with plug-ins that damage their own memory.

## Two packages

Blood's HTTP client needs six capabilities, such as the network and the clock. A program without HTTP does not have to
download the client or permit those capabilities, so the client is in the package `extism.http`. The package `extism` needs only
`Fs`, to read the files of plug-ins.
