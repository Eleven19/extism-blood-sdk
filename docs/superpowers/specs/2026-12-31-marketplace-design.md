# Design: a rental marketplace of plug-ins, and its guides

An example application for extism-blood-sdk, made of plug-ins that use each other, and a series of guides that explain it in
small steps. All plug-ins use extism-blood-pdk.

Status: approved by Damian on 2026-12-31. Damian selected the approach, and then asked for a common inventory plug-in and for many payment
plug-ins: credit cards, Apple Pay, Google Pay and PayPal. Text with "(my call)" is a choice of the author.

## Why

Users of the SDK see how one host calls one plug-in. They do not see how many plug-ins become one application. With good design,
Extism can give much of what the WebAssembly Component Model gives: typed interfaces, components that use each other, and
isolation. Mature Extism projects do this. moonrepo has its own plug-in kit on top of Extism's kit, and its plug-in authors do
not see Extism. Users need an example of that, and deep guides that they can read in parts.

## Goals

- A user can run a marketplace in which three rental plug-ins (sailboats, jet skis, videos) use one inventory plug-in, and the payment
  plug-in that the customer selects.
- A user sees the two ways to share: one plug-in that all others use, and many plug-ins that do the same job.
- A user can add a new kind of rental or a new way to pay to a clone of the repository, and the host needs no new build.
- A user can copy the structure for an application of their own.
- The guides say what the Component Model does for you, and what you must do yourself with Extism.
- The repository has an example with a plug-in and its host together. Today, the plug-ins of its examples are in the PDK repository.

## Non-goals

- A new API in the package `extism`. A package such as `extism.compose` can come later, from what this example teaches.
- A web interface or a database.
- Real payments. All payment plug-ins are simulations, and say so. They have no connection to the companies whose names they use, and
  the examples use only the public test numbers for cards.
- A calendar. The inventory counts units, and does not know dates.
- A payment plug-in that uses another one, such as Apple Pay with a Visa card behind it. It is possible, but the payment plug-ins are in
  one list, and Blood does not permit two of them to change at the same time (my call).
- Plug-ins in other languages. The contract describes its JSON, so they are possible (my call).
- A change in the PDK repository.

## Anti-goals

- An example so large that nobody reads it. If a part does not teach something that a guide explains, it does not go in.
- A guide that says Extism and the Component Model are equal. They are not, and the guides name the gaps.
- Code in a guide that no test runs.

## Approaches

| Approach | For | Against |
| --- | --- | --- |
| **1. An application kit, as moonrepo (selected)** | The code of a plug-in has no Extism, C or JSON. Nearest to the Component Model | The most packages |
| 2. Shared types only | Fewer packages | Each author writes the C file and the import code again |
| 3. The host does each step, and plug-ins never use each other | The simplest. No nested calls | It does not show plug-ins that use each other, which is the main point |

Damian selected 1, because it shows how projects such as moonrepo use Extism. One guide explains when 3 is better.

A second decision: the code that connects the plug-ins is part of the example, and users copy it. It becomes a package later.

## What moonrepo does

Read from the source of `moonrepo/proto` (`fdc82a4`), `moonrepo/moon` (`2c6f48e`) and `moonrepo/plugins` (`8a7aa5c`):

- `*_pdk_api` has the types that the host and the plug-ins share. `*_pdk` has the wrappers around host functions, on top of
  `extism_pdk`. `warpgate` and `moon_plugin` load plug-ins and keep them in a registry. `*_pdk_test_utils` is for tests.
- At load, the host calls a function such as `register_tool`. Its output has the name, the plug-in version, and
  `minimum_proto_version`.
- Most other functions are optional. The host asks `has_func` before it calls them.
- The host functions of moon that load projects, tasks and config give data of the host. None of them calls another plug-in.

The marketplace takes the first three points, and adds plug-ins that use each other.

## The packages

All are in `examples/market/`, and are members of the workspace:

| Folder | Package | What it is | Depends on |
| --- | --- | --- | --- |
| `api` | `market.api` | The contract: types, names of functions, version | nothing |
| `pdk` | `market.pdk` | The kit for authors of plug-ins, with the C import file | `market.api`, `extism_pdk` |
| `host` | `market.host` | A library that loads, checks and connects the plug-ins | `market.api`, `extism` |
| `program` | `market` | The command line of the marketplace | `market.host`, `market.api`, `extism` |
| `testing` | `market.testing` | The program `market-check`, which checks if a finished `.wasm` file obeys the contract | `market.host`, `market.api`, `extism` |
| `inventory` | `inventory` | Knows how many units of each offer are free. All rentals can use it | `market.api`, `market.pdk` |
| `sailboats` | `sailboats` | Rents by the day, and has few units | `market.api`, `market.pdk` |
| `jetskis` | `jetskis` | Rents by the hour, and needs a licence number | `market.api`, `market.pdk` |
| `videos` | `videos` | Rents by the night. It has no limit of units, so it does not use the inventory | `market.api`, `market.pdk` |
| `card` | `card` | Pays with a credit card. One module for Visa, Mastercard, American Express and Discover | `market.api`, `market.pdk` |
| `applepay` | `applepay` | Pays with an Apple Pay token | `market.api`, `market.pdk` |
| `googlepay` | `googlepay` | Pays with a Google Pay token | `market.api`, `market.pdk` |
| `paypal` | `paypal` | Pays with the email address of an account | `market.api`, `market.pdk` |

These are 13 small packages. Each plug-in is one file of about 30 lines, its tests, and its `package.blood`. The work added a package for
tests only, `market.fixtures` in `fixtures/`. It makes small modules in the text format, for the tests of the host and of the contract check.

**One module, four cards.** The host opens `card.wasm` four times, with a different config: the brand, the first digits, the number of
digits, and a test number, which `method` shows as the example. To the host, these are four plug-ins. This shows that a plug-in is a module **and** its config. The first digits can be ranges:

| Card | First digits | Digits |
| --- | --- | --- |
| Visa | `4` | 16 |
| Mastercard | `51-55,2221-2720` | 16 |
| American Express | `34,37` | 15 |
| Discover | `6011,644-649,65` | 16 |

The builder checked these numbers against a public source. The table is a simple version of the real rules.

The library and the program are two packages, because Blood does not permit a `main` with `std.sys.Host` in a package that others
depend on.

`extism_pdk` comes from its Git tag `v0.3.0`.

**Where a new plug-in lives (my call).** The guide adds `kayaks` as a folder in a clone of the repository, as a member of the
workspace. This needs no release and no grants. In a real project, the owner publishes the kit, and authors add it with
`blood pkg add`. Then Blood asks the author one time to grant the C code of `extism_pdk`. "Make a kit" says this: the kit hides
Extism from the code, but not from the list of permissions.

A second, smaller example is in `examples/hello/`, with a plug-in and its host. The first guide uses it (my call).

## The contract

`market.api` has types that derive `std.Json`. Names can change a little in the plan, but not the meaning.

A rental plug-in exports:

| Function | Input | Output | |
| --- | --- | --- | --- |
| `register` | nothing | `Registration { api, id, title }` | Required |
| `offers` | nothing | A list of `Offer { id, title, cents, unit, needs }` | Required |
| `book` | `Order { offer, count, customer, fields }` | `Booked.Done { booking }` or `Booked.Refused { reason }` | Required |
| `terms` | The id of an offer | Text | Optional |

- `cents` is the price of one unit of time, as an integer. `unit` is a word, such as `day`. `Offer` also has `stock`, an optional number of
  units for the inventory.
- `needs` is a list of `Need { name, example }`. A jet ski needs `licence`. The host asks the customer for the fields, and does not
  know what they mean. Thus a new kind of rental needs no change in the host.
- `Booking` has a text for the customer and the receipt.

A rental plug-in can import two functions from the host:

| Function | Input | Output | Who answers |
| --- | --- | --- | --- |
| `hold` | `Hold { offer }` | `Held.Ok`, `Held.None` or `Held.Unavailable` | The inventory |
| `charge` | `Charge { cents, what }` | `Paid.Ok { receipt }`, `Paid.Declined { reason }` or `Paid.Unavailable` | The payment plug-in of the customer |

A rental plug-in does not know which payment plug-in answers, and never sees a card number.

The inventory plug-in exports `register`, and:

| Function | Input | Output |
| --- | --- | --- |
| `stock` | `Stock { item, units }` | nothing |
| `take` | `Take { key, item }` | `Held` |
| `release` | `Release { key }` | `Released { units }` |
| `left` | A list of items | The free units of each |

Each payment plug-in exports `register`, and:

| Function | Input | Output |
| --- | --- | --- |
| `method` | nothing | `Method { needs }`, with the fields that the customer must give, such as `number` or `token` |
| `pay` | `Payment { key, seller, customer, cents, what, fields }` | `Paid` |
| `refund` | `Refund { key }` | `Refunded { cents }` |

All payment plug-ins obey the same contract. That is why the customer can select one, and why a new one needs no change in the host.

`take`, `release`, `pay` and `refund` are safe to repeat. The same `key` holds one unit, gives the same receipt, and takes the money one
time. To release or refund a key that nobody used gives 0 and is not an error.

**Refusals are values.** A business answer, such as "no licence" or "no unit is free", is part of the output. An Extism error always
means that the plug-in is defective. In the kit, an author still writes `fail`: the kit changes the failure of `book` into
`Booked.Refused`, and the failure of `pay` into `Paid.Declined`.

### Versions

`Registration.api` is one integer, and starts at 1. The host has a list of the numbers that it accepts, now only 1 (my call).

- These changes keep the number: a new optional function, and a new optional field. Blood's JSON ignores a field that it does not know.
- These changes need a new number: a new case of `Paid`, `Held` or `Booked`, a field that must be there, and a different meaning. Blood's JSON
  refuses a case that it does not know.
- If a plug-in needs a host function that the host does not have, it does not load.

moonrepo uses a minimum version of the host instead. The guide compares both.

## The kit

`market.pdk` hides Extism:

- `service Inventory { fn hold(..) -> Held }` and `service Payments { fn charge(..) -> Paid }`. Each has one layer that calls the host
  and one for tests, `Inventory.Fake` and `Payments.Fake`.
- One `run_*` function for each export. It reads the input, runs a Blood function with types, and writes the output.
- For payments, `run_pay` and `run_refund` also keep the keys and the receipts. The author of a payment plug-in writes only the check of
  the fields, such as the digits of a card number.
- `find_offer`, `hold`, `charge` and `amount`, the steps that all rental plug-ins do, with one type of failure, `NotBooked`. `stop` ends a call
  if the plug-in cannot work, such as without its config.
- `service Store`, with `get` and `set`, on the variables of Extism, and a layer for tests. The inventory and the payments keep their
  data there (my call).
- `service Settings`, to read the config of the plug-in, and a layer for tests. The card plug-in reads its brand there.
- `imports.c`, one time for all plug-ins.

A scratch test of 2026-12-31 built and ran the `charge` part of this with Blood 0.0.28. A plug-in that does not use `Payments` does not import
`charge`. A second test opened seven small modules,
and used three of them in one booking.

## The host

### The list of plug-ins

A file `market.json` says what the marketplace has. moonrepo also has its plug-ins in a config file. Paths are relative to this file:

```json
{
  "inventory": { "module": "inventory.wasm" },
  "rentals": [{ "module": "sailboats.wasm" }, { "module": "jetskis.wasm" }, { "module": "videos.wasm" }],
  "payments": [
    { "module": "card.wasm", "config": { "id": "visa", "title": "Visa", "prefixes": "4", "digits": "16", "example": "4242424242424242" } },
    { "module": "card.wasm", "config": { "id": "discover", "title": "Discover", "prefixes": "6011,644-649,65", "digits": "16", "example": "6011111111111117" } },
    { "module": "applepay.wasm" },
    { "module": "googlepay.wasm" },
    { "module": "paypal.wasm" }
  ]
}
```

A list is better than a folder: a file does not become part of the application because someone copied it there, and one module can be
there more than one time (my call). To add a plug-in, add a line.

### The session

The plug-ins keep the stock and the payments in memory, so the program stays open and reads commands. A script can also give it the
commands on the standard input:

```text
$ market plugins/market.json
> offers
sailboats/day-sailer    Day sailer, 6 m          250.00 per day     2 left
jetskis/sport           Sport jet ski             90.00 per hour    1 left    needs licence
videos/night-tide       Night Tide                 4.00 per night

> methods
visa        Visa          needs pay.number
discover    Discover      needs pay.number
applepay    Apple Pay     needs pay.token
googlepay   Google Pay    needs pay.token
paypal      PayPal        needs pay.email

> book jetskis/sport 2 Ada visa licence=NO-123 pay.number=4242424242424242
booked b-1: Sport jet ski, 2 hours, 180.00, receipt visa-1

> book jetskis/sport 1 Ben paypal licence=NO-456 pay.email=ben@example.com
refused: no unit is free

> return b-1
> terms sailboats/day-sailer
```

`return` gives the unit back to the inventory. The payment stays.

A field with `pay.` goes only to the payment plug-in. All other fields go only to the rental plug-in.

### Load

For each line, the host opens the plug-in with its limits, calls `register`, and checks the version of the contract, the id, and that the
required functions are there. Then it gives the stock of each offer to the inventory. A plug-in that fails is not used. The program writes
the reason to the standard error, and the other plug-ins continue. The same id two times is a failure of the second one. Without an
inventory or without a payment plug-in, the program stops.

### Connect

A booking is one call of `book`, with one closure that answers `hold` and `charge`:

```text
             book                 hold                take
customer -> host -> jetskis  ----------->  host  ----------->  inventory
                       |         charge                pay
                       +---------------->  host  ----------->  visa, applepay, paypal ...
```

The closure:

1. Permits `hold` only for the offer of this booking.
2. Refuses `charge` if the offer has stock and nothing is held, or if the amount is not the price multiplied by the count.
3. Adds what the rental plug-in must not decide: the key of the booking, the id of the seller, the customer, and the fields for the payment.
4. Calls the other plug-in and gives back its answer. If that call fails, the answer is `Unavailable`.

Thus a rental plug-in cannot use a different name, take a different price, or see a card number. The inventory and the payment plug-ins get
no functions of the marketplace.

The inventory, the list of payment plug-ins, and the list of rental plug-ins are three separate values, and not fields of one struct. Blood
refuses to change two parts of one struct at the same time, and a scratch test showed this. The guide explains it.

### Failures

The host writes down each step before it does it: held, paid. The booking stays only if `book` returns `Booked.Done` with the receipt that
`pay` gave. In each other case, the host undoes the steps in the opposite order: `refund`, then `release`, with the key of the booking. This
includes a rental plug-in that is refused, stops, or is too late after the payment, and a payment with an unknown result. If one of these
also fails, the program prints the key and says that a person must look at it.

A rental plug-in has a time limit of 5 s, and the inventory and the payment plug-ins 1 s. The limit of the caller includes the called
plug-ins, so it must be larger than their sum. Each plug-in has a memory limit, and no plug-in can use HTTP.

The stock and the payments are variables of the plug-ins, so they end with the program. The guide says this, and says what a real payment
plug-in does: it gives the key to the payment company.

## The contract check

`market-check MODULE [NAME=VALUE]...` tells the author of a plug-in if the host will accept it. It uses the finished `.wasm` file, so it works for each
language. For a rental plug-in, it checks that:

- the module loads, registers, and has valid offers with different ids;
- each offer can be booked with the examples of its needs, holds a unit if it has stock, and charges its price one time;
- no free unit, a declined payment, an unknown offer and a missing field each give `Booked.Refused`.

For a payment plug-in, it checks that the examples of its needs pay, that a missing field is declined, that the same key pays one time, and
that a refund is safe to repeat. For the inventory, it does the same with `take` and `release`. The pairs are the config. The kind of plug-in
comes from its functions `book`, `pay` or `take`.

The Component Model checks types before it connects two components. Extism cannot, so this program and `register` do that work.

## The guides

A new section of the site, "Build an application", with one subject for each page. Each page has one idea, code from the example, and
something that the reader can do at the end:

| Page | Subject |
| --- | --- |
| A plug-in and its host | The smallest pair, in one workspace, with the PDK and the SDK |
| The marketplace | What it does, how to run it, and a map of the parts |
| Design a contract | Types, required and optional functions, refusals and errors |
| Make a kit | Hide Extism from authors. How moonrepo does it |
| Write a rental plug-in | A new one, kayaks, from an empty file to the marketplace, without a change in the host |
| Share one plug-in | The list of plug-ins, the closure, and the inventory that all rentals use |
| Select one of many | Payment plug-ins with one contract. One module for four cards. A new way to pay |
| When a plug-in fails | Time limits in nested calls, keys, and how the host undoes a booking |
| Trust | Who sees the card number, who adds the identity, what each plug-in can import, limits |
| Change the contract | Versions, optional functions, and the contract check |
| Extism and the Component Model | A comparison with the gaps, when to use which, and when the host must do each step itself |

The comparison is about version, types, composition, capabilities, resources and languages. The writer checks each statement about
the Component Model against its documentation, and the page gives the date.

`docs/examples.md`, `docs/host-functions.md`, the README and the changelog get links to the new pages. The language is Simplified
Technical English, as in the other guides.

## Tests

- `blood test`: each plug-in without Wasm, with the `Fake` layers. The host with small modules in the text format, for each failure in this
  document. A new test in `core` for a call from plug-in to plug-in, which has no test today.
- `scripts/market.sh` builds all plug-ins, runs the contract check on each, gives the program a list of commands, and compares its
  output. The guides show the same files that this script runs. It also follows the kayak guide in a copy of the repository, and uses the same
  `market` program before and after.
- CI runs both on Linux and macOS. The script needs `wasm-ld`, which CI has.

## Left to the builder

The names of small types and functions, the prices, the text of messages, the form of the diagrams, the number of offers, and how the
guides divide the code. The builder can also join or divide pages, if each page keeps one idea.

## What a user must have

Blood 0.0.28, and `clang` and `wasm-ld` from LLVM 22. The packages of the SDK do not change, so a new release is not necessary. The
site changes with the merge.
