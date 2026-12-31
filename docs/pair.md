# A plug-in and its host

At the end of this page, you have a plug-in and the program that uses it, in one repository. The larger examples on the next
pages have the same form.

## Two packages

A plug-in and its host are two programs. The plug-in is a Wasm module, and the host is a program for your computer. Thus they
are two packages, and one workspace has them both:

| Folder | Package | It needs |
| --- | --- | --- |
| `examples/hello/plugin` | `hello_plugin` | `extism_pdk`, from [extism-blood-pdk](https://eleven19.github.io/extism-blood-pdk/) |
| `examples/hello/host` | `hello_host` | `extism`, from this repository |

No package needs both. The two programs agree only on the name of a function, and on the bytes that go in and out.

![One workspace contains two packages: hello_host, which needs extism and builds a program, and hello_plugin, which needs
extism_pdk and builds a Wasm module. At run time, the host sends hello("Ada") through a gap in the wall, and the plug-in
returns "Hello, Ada!".](pictures/pair.svg)

## The plug-in

```blood examples/hello/plugin/hello_plugin.blood
```

`run` is ordinary code, and `hello` is the function that the host sees. The package file gives the name of each exported
function in `symbols`:

```blood examples/hello/plugin/package.blood
```

The plug-in has no `caps`, so it cannot use files, the network or the clock.

## The host

```blood examples/hello/host/hello_host.blood
```

[Start a host](start.md) explains these lines.

## Test the plug-in without Wasm

`extism_pdk.Host.Capture` is a host for tests. It gives an input to the function, and keeps the output:

```blood examples/hello/plugin/hello_plugin_tests.blood
```

`blood test hello_plugin` compiles this test for your computer. Thus it is quick, and you do not have to build the module.

## Build and run both

You need the tools of [Install](install.md), and `wasm-ld` for the plug-in.

```sh examples/hello/run.sh
```

It prints `Hello, Ada!`.

## Try it

Change the text in the plug-in, and build only the plug-in. The host is the same file as before, and prints your new text.

The next page has many plug-ins that use each other: [The marketplace](marketplace.md).
