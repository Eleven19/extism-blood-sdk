# Examples

The repository has a [WASI command](wasi.md), a [WASI reactor](wasi-streams.md) and two applications with their own plug-ins, [hello](#hello) and
[market](#market). Three more hosts each call a plug-in from the [examples of the
PDK](https://eleven19.github.io/extism-blood-pdk/examples/). CI builds them and compares their plug-ins in this SDK, in
Extism's own library and in the Extism CLI.

## greet

Sends [JSON](calls.md#use-json) to a plug-in, and gives it a [config](manifest.md#config).

```blood examples/greet/greet.blood
```

## loud

Gives a [function of its own](host-functions.md) to a plug-in.

```blood examples/loud/loud.blood
```

## relay

Lets a plug-in send [HTTP requests](http.md) to a server on the same computer.

```blood examples/relay/relay.blood
```

## The package file

A host needs the SDK as a dependency. With HTTP, it needs a second one:

```blood examples/relay/package.blood
```

## Run them

You need the tools of [Install](install.md), and `wasm-ld` for the plug-ins. Then:

```sh
git clone https://github.com/Eleven19/extism-blood-sdk.git
git clone https://github.com/Eleven19/extism-blood-pdk.git

cd extism-blood-pdk
blood build loud.loud --target wasm32-unknown-unknown --emit cdylib -o loud.wasm

cd ../extism-blood-sdk
blood build loud.main -o dist/loud
dist/loud ../extism-blood-pdk/loud.wasm hello
```

It prints `HELLO!`.

## hello

A plug-in and its host, in one workspace. [A plug-in and its host](pair.md) explains it.

```sh examples/hello/run.sh
```

## market

A marketplace of plug-ins that use each other. You can rent boats and videos, and pay in seven ways. All payments are
simulations. Start with [The marketplace](marketplace.md).

## ext_host

A Morphir-inspired extension host CLI using the optional `extism.extensions` helpers for discovery, version and
dependency checks, typed JSON calls and safe live replacement while active calls finish. See
[Build an extension host](extension-host.md).
