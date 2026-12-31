# Change the contract

At the end of this page, you know which changes stop an old plug-in, and how the host finds such a plug-in.

Your host gets a new version, and the plug-ins of other people stay as they are. They have the old types inside. No compiler
sees both sides, so the contract needs a number.

## The number

Each plug-in says which version of the contract it uses. The kit writes it, so an author cannot forget it:

![The host accepts contract version 1. At register, a plug-in with api 2 is refused and not used, while two plug-ins with
api 1 connect through the wall and work.](pictures/versions.svg)

```blood examples/market/api/api.blood#VERSION,Registration
```

The host reads the number first, before it looks at the functions, because another version can have other functions:

```blood examples/market/host/load.blood#register
```

## What needs a new number

| Change | New number? | Why |
| --- | --- | --- |
| A new optional function | No | The host asks `plugin.has` first |
| A new optional field | No | An old reader ignores a field that it does not know |
| A new function that must be there | Yes | Old plug-ins do not have it |
| A new field that must be there | Yes | Old plug-ins do not write it |
| A new case, such as `Paid.Later` | Yes | An old reader refuses a case that it does not know |
| A new meaning of a field, such as euros | Yes | Nobody sees it, and all is wrong |

A test shows the second and the fifth line for Blood. If plug-ins in other languages read your JSON, tell their authors the
same rules:

```blood examples/market/api/api_tests.blood#accepts missing optional fields and unknown fields,refuses an answer that it does not know
```

A new function of the host needs no number. A plug-in that imports it does not load in an old host, and the message has the
name of the function.

## Two versions at the same time

The marketplace accepts only version 1. When there is a version 2, a host can accept both for some time. Keep the old types
in a second package, and change the old values into the new ones directly after the call. The rest of the host then sees only
the new types.

## A number or a minimum version

moonrepo does it differently. The output of `register_tool` has a field `minimum_proto_version`: the plug-in says which
version of the program it needs.

| | One number for the contract | A minimum version of the host |
| --- | --- | --- |
| Good if | There can be more than one host | There is one host, with good release notes |
| The host knows | If it understands the plug-in | If it is new enough for the plug-in |
| It does not find | A plug-in that needs a new optional function of the host | A plug-in that is too old for the host |

## Check a finished module

The number says what the author wanted, and not if it is correct. `market-check` uses the module and compares:

```sh
examples/market/dist/market-check examples/market/dist/jetskis.wasm
```

It plays the inventory and the payments itself. It also asks for things that must not work, such as an order without a
licence. This is the test that finds a plug-in which charges a wrong price:

```blood examples/market/testing/check_tests.blood#finds a rental that charges a different price
```

Give such a program to the authors, and run it in the CI of each plug-in. It works with modules of all languages, because it
needs only the finished file.

## Try it

Change `VERSION` to 2, build only `videos`, and start the marketplace. It says why it does not use the videos, and the rest
works.

The last page of this section compares all this with a standard: [Extism and the Component Model](components.md).
