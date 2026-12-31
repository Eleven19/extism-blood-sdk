# Extism and the Component Model

At the end of this page, you can decide between Extism and the WebAssembly Component Model for an application of plug-ins.

The Component Model is a standard in progress, for Wasm programs that use each other. It does much of what the pages before
did by hand. Extism is a library that makes one thing easy: a host calls a plug-in with bytes. This page uses the
documentation of the Component Model of **2026-12-31**. The links are at the end. Both projects change, so look there before
you decide.

## Side by side

| | Component Model | Extism, as in the marketplace |
| --- | --- | --- |
| Types | Interfaces in a language of their own, WIT, with records, variants, lists and results | Bytes. You select JSON and write [the types](contract.md) |
| Who checks them | Tools compare the interfaces when they connect two components | Your host, at `register`, and [`market-check`](versions.md#check-a-finished-module) |
| Connect two plug-ins | A component can contain others, and connects their imports and exports | [Your host](shared.md#connect-them) does it in each call |
| The result | One file, for each host that has the imports that are left | A list of modules, for your host |
| Memory | Each component has its own | Each plug-in has its own |
| What a plug-in can use | Only its imports. The parent decides who gives each of them | Only its imports. Your host decides |
| Things that are not data, such as an open file | Resources: handles, which the receiver owns or borrows | None. The marketplace uses a key in a text |
| Calls that wait | `future` and `stream`, from WASI 0.3 | One call at a time for each plug-in. [Open more](tasks.md) to do more |
| Versions | A package has a version, and WIT can say since when a function is there | [You make the rules](versions.md) |
| Languages for plug-ins | The guides are for C, C++, C#, Dart, Go, JavaScript, Python, Rust and MoonBit | The [kits of Extism](https://extism.org/docs/concepts/pdk), and extism-blood-pdk |
| How to run it | Wasmtime and `jco` have guides | The SDKs of Extism, and this one |

They are not equal. The Component Model describes how components fit together, and tools can check it before a program runs.
With Extism, a wrong type is a failed call in the running program.

![Two designs side by side. Left, Component Model: Part A and Part B sit inside one composed file and connect directly. Right,
Extism: plug-in A and plug-in B sit in separate rooms behind walls and talk only through the host.](pictures/composed.svg)

## What you must do with Extism

This is the list of what the marketplace adds. If you use Extism for plug-ins that use each other, you need an answer to each
line:

1. A package with [the types and the names of the functions](contract.md).
2. [A version](versions.md), and a check when a plug-in loads.
3. [A kit](kit.md), so that an author does not write imports and JSON.
4. [A closure](shared.md#connect-them) in the host that connects the plug-ins.
5. [Rules for trust](trust.md): who writes which value.
6. A program that [checks a finished module](versions.md#check-a-finished-module).

Two things you do not get at all: resources, and one file that contains many plug-ins with their connections.

Some work is yours with both. Neither of them knows that a [payment must go back](failures.md) if there is no boat, or that a
price is wrong.

## When to use which

**Extism** is good if your host calls plug-ins, and only a few of them use others through it. It is also good if your authors
want to start quickly, or if your host is written in Blood. The documentation of the Component Model has no guide for Blood.

**The Component Model** is good if the plug-ins of different teams must fit together without your host, if you pass open
things such as files or streams, or if you want one contract for hosts that you do not own. Its documentation says that the
tools which connect components are "in their early stages".

## Or let the host do each step

There is a third way, and it is the simplest. No plug-in uses another one. The host calls them one after the other:

![The host calls three plug-ins in order, each behind its own wall. 1. The host calls quote(order) on Jet skis and gets back
the text and price. 2. The host calls take(key, item) on Inventory. 3. The host calls pay(key, price) on Visa and gets back
a receipt. 4. The host calls confirm(receipt) on Jet skis for the customer text.](pictures/each-step.svg)

There is no closure and no call inside a call. Each plug-in has its own time limit, and a payment plug-in that is slow does
not use the time of the rental plug-in. The host can write each step to a disk.

Use it if each rental has the same steps. The marketplace does not use it, because a rental plug-in there decides for itself:
a video needs no inventory, and a new plug-in could charge only after a check of its own. If you do not need that, use the
simple way.

## Sources

Read on 2026-12-31:

- [Why the Component Model?](https://component-model.bytecodealliance.org/design/why-component-model.html), about memory and
  imports
- [Interfaces](https://component-model.bytecodealliance.org/design/interfaces.html), about the check of types
- [Composing components](https://component-model.bytecodealliance.org/composing-and-distributing/composing.html), about tools
- [Creating components](https://component-model.bytecodealliance.org/language-support.html), about languages
- [Running components](https://component-model.bytecodealliance.org/running-components.html), about Wasmtime and `jco`
- [Introduction](https://component-model.bytecodealliance.org/introduction.html), about WASI 0.3
- [Explainer](https://github.com/WebAssembly/component-model/blob/main/design/mvp/Explainer.md), about components in
  components
- [WIT](https://github.com/WebAssembly/component-model/blob/main/design/mvp/WIT.md), about types, handles and versions
- [Canonical ABI](https://github.com/WebAssembly/component-model/blob/main/design/mvp/CanonicalABI.md), about resources
