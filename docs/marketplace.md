# The marketplace

At the end of this page, you can use a marketplace on your computer that is made of plug-ins. Each page after it explains one
part.

![A harbor. Ada and Ben wait at the blue kiosk of the host. On the pier are three huts, one each for sailboats, jet skis and
videos, with a red plug-in in each window. Behind them are the inventory with its boxes, and a long house for payments with
seven windows.](pictures/harbor.svg)

You can rent sailboats, jet skis and videos, and pay with a card, Apple Pay, Google Pay or PayPal. **All payments are
simulations.** The plug-ins have no connection to these companies, no money moves, and only public test numbers are in the
examples.

## Run it

Build the plug-ins and the programs:

```sh examples/market/build.sh
```

Then start the marketplace in the root of the repository, with its list of plug-ins:

```sh
examples/market/dist/market examples/market/market.json
```

`offers`, `methods` and `help` are good first commands. `quit` stops the program. A test gives the program these lines:

```text examples/market/session/commands.txt
```

It prints:

```text examples/market/session/output.txt
```

Look at three of these answers:

- The second booking has a card number that is not a Visa number. The payment is declined, and the marketplace gives the jet
  ski back to the inventory. Thus the third booking can have it.
- Ben gets no jet ski, because Ada has the only one. After `return b-3`, the same command works.
- `pay.number` goes only to the payment plug-in. The rental plug-in never gets a card number.

## Who uses which plug-in

A plug-in cannot call another plug-in. It asks the host, and the host asks the other one:

![Ada wants a jet ski for two hours, and asks the host to book it. 1. The host calls book of the plug-in for jet skis. 2. The
plug-in asks the host to hold a unit. 3. The host calls take of the inventory. 4. The plug-in asks the host to charge 180.00.
5. The host calls pay of the plug-in Discover. 6. Discover gives the receipt discover-1 back. 7. The plug-in for jet skis
says that it is booked. All arrows start or end at the host.](pictures/booking.svg)

There are two ways to share a plug-in here:

- **One for all.** Each rental plug-in with a stock uses the same [inventory](shared.md).
- **One of many.** All payment plug-ins do the same job, and the customer selects one of them.

## The parts

| Folder in `examples/market` | What it is |
| --- | --- |
| `api` | [The contract](contract.md): the types that all parts use |
| `pdk` | [The kit](kit.md) for the authors of plug-ins |
| `sailboats`, `jetskis`, `videos` | The [rental plug-ins](rental.md) |
| `inventory` | The plug-in that knows how many units are free |
| `card`, `applepay`, `googlepay`, `paypal` | The payment plug-ins. `card` is four of them |
| `host` | A library that loads the plug-ins and connects them |
| `program` | The command line |
| `testing` | The program `market-check`, for authors of plug-ins |

These are 13 packages. One more, `fixtures`, makes small Wasm modules for the tests of the host. A plug-in depends only on
`api` and `pdk`. The host depends only on `api` and on this SDK. No part of the host has the name of a plug-in, and
`market.json` is the only place where all come together.

## Try it

Remove the line of `jetskis` from `market.json`, and start the program again. You do not have to build it again. JSON has no
comma after the last entry of a list, so if you remove the last line, also remove the comma before it.

The next page shows what the parts agree on: [Design a contract](contract.md).
