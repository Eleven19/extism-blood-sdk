# Write a rental plug-in

At the end of this page, the marketplace rents kayaks. You write one new plug-in, and you do not change or build the host.

You need a clone of the repository, and the marketplace from [the page before](marketplace.md#run-it).

## 1. Make the package

Make the folder `examples/market/kayaks`, with this `package.blood`:

```blood docs/kayaks/package.blood
```

Then add `"examples/market/kayaks"` to `members` in the file `workspace.blood`, in the root of the repository.

## 2. Say what you rent

Now write `kayaks.blood`. Start with the offers. There are four kayaks, and the price is in cents:

```blood docs/kayaks/kayaks.blood#offers
```

An offer without `stock` has no limit, as the videos.

## 3. Book it

The order of these steps is important: find the offer, hold a unit, and take the money last.

![Three steps lead from left to right into Booked: find_offer, hold and charge. Each step has a red exit down to
Booked.Refused if the offer is unknown, there is no stock, or the payment is declined.](pictures/rental-steps.svg)

```blood docs/kayaks/kayaks.blood#book
```

- `find_offer` refuses an offer that you do not have.
- `hold` refuses the order if no kayak is free.
- `charge` calculates the price, and refuses the order if the payment is declined.

Each of them can fail, and `?` gives the failure to the kit. You do not give a kayak back when the payment is declined: the
host does that for all plug-ins.

## 4. Export the functions

```blood docs/kayaks/kayaks.blood#export_register,export_offers,export_book
```

The host calls these three. The first text of `run_register` is the id. It must be different from the id of each other
plug-in.

## 5. Test it without Wasm

Write `kayaks_tests.blood`. The inventory always has a unit, and the payment gives a receipt that shows the price:

```blood docs/kayaks/kayaks_tests.blood
```

## 6. Build it and check it

```sh docs/kayaks/build.sh
```

`market-check` uses the finished module as the marketplace does. It tells you if the plug-in charges a wrong price, books
without a free unit, or accepts an offer that does not exist. If all is good, it prints `ok: kayaks obeys version 1 of the
contract`.

## 7. Add it to the marketplace

Add one line to `rentals` in `examples/market/market.json`, with a comma between it and the line before it:

```json docs/kayaks/line.json
```

Start the program that you built before, and rent a kayak:

```text
> book kayaks/river 3 Ada visa pay.number=4242424242424242
booked b-1: River kayak, 3 hours, 45.00, receipt visa-1
```

A test in this repository follows these steps. It compares the program `market` before and after, and it is the same file.

## Try it

Rent the kayaks only to people who can swim. Add a `Need` to the offer, and refuse an order without it, as `jetskis` does.
`market-check` then also checks that you refuse it.

The next page shows how the host gives one inventory to all rentals: [Share one plug-in](shared.md).
