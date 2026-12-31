# Make a kit

At the end of this page, you know how to give the authors of your plug-ins a small library, so that their code has no Extism,
no C and no JSON.

This is the most important lesson of the large Extism projects. [moonrepo](https://moonrepo.dev) has the tools
[proto](https://github.com/moonrepo/proto) and [moon](https://github.com/moonrepo/moon). An author of a proto plug-in uses
proto's own kit, which is a layer on top of the kit of Extism. moonrepo has four parts, and the marketplace has the same
ones:

| Part | proto | The marketplace |
| --- | --- | --- |
| The types that both sides use | `proto_pdk_api` | `market.api` |
| The kit for authors | `proto_pdk` | `market.pdk` |
| What loads the plug-ins | `warpgate` | `market.host` |
| Help for tests | `proto_pdk_test_utils` | The `Fake` layers of `market.pdk`, and `market-check` |

## What the author sees

The kit has a service for each thing that a plug-in can ask:

```blood examples/market/pdk/services.blood#Inventory,Payments
```

A function of a plug-in says what it uses, with `needs`. This one can hold a unit and take money, and nothing else:

```blood examples/market/jetskis/jetskis.blood#book
```

`market.pdk.hold` and `market.pdk.charge` call the services, and fail if the answer is not good. The kit makes
`Booked.Refused` from each failure:

```blood examples/market/pdk/run.blood#run_book
```

An exported function is then one line:

```blood examples/market/jetskis/jetskis.blood#export_book
```

## What the kit hides

![Your plug-in code sits above the kit lid and calls market.pdk.hold or charge. Under the lid sit three layers: market.pdk
writes and reads JSON, extism_pdk stores bytes in a block, and imports.c imports from extism:host/user to cross the wall to
the host.](pictures/layers.svg)

A plug-in imports the functions of the host from the module `extism:host/user`. Blood cannot name the module of an import, so
the kit has one small C file. An author never sees it:

```c examples/market/pdk/imports.c
```

A layer connects the service with this import. It writes the JSON, calls the host, and reads the answer:

```blood examples/market/pdk/layers.blood#Imports,Inventory.Market
```

If the answer is not in the contract, the layer returns `Unavailable`. Thus the author has one case for all of these
problems.

`Live` puts all layers together. The compiler keeps only what a plug-in uses: the module of `videos` does not import `hold`,
because videos have no stock. You can see that with `python3 scripts/imports.py examples/market/dist/videos.wasm
extism:host/user`.

## Give the author a host for tests

Each service has a second layer, which answers without a host:

```blood examples/market/pdk/layers.blood#Inventory.Fake,Payments.Fake
```

A test of a plug-in is then a normal test, with the answers that you want to see:

```blood examples/market/jetskis/jetskis_tests.blood#books a jet ski
```

## What a kit cannot hide

The marketplace has all packages in one repository. In a real project, the author has a repository of their own, and adds
your published kit with `blood pkg add`. The kit contains C code, from `imports.c` and from `extism_pdk`. Blood asks the
author one time to permit it, and the file of the workspace keeps the answer. Thus Extism is not in the code, but it stays in
the list of permissions.

## Try it

Find the word `extism` in the folder `jetskis`. It is not there.

The next page uses the kit: [Write a rental plug-in](rental.md).
