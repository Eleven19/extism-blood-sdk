# Design a contract

At the end of this page, you can write down what a host and its plug-ins say to each other, as types that the compiler checks
on both sides.

Extism gives you functions that take bytes and return bytes. All other rules are yours. If you do not write them down, each
author of a plug-in must guess them. Put them into a package of their own, which has no other code.

## Types that become JSON

The package `market.api` has only types and names. Here is what `book` takes, and what it returns:

```blood examples/market/api/api.blood#Order,Booking,Booked
```

`@derive(std.Json)` makes the code that writes and reads JSON. This test shows the form, for an author with another language:

```blood examples/market/api/api_tests.blood#writes the JSON that other languages can read
```

Blood checks the types in the host and in the plug-in. Nothing checks that both have the same version of `market.api`, so
each plug-in also says which version it uses. An author with another language does not need `market.api`: the JSON is the
contract.

## Which functions there must be

The contract gives the names of the functions that a plug-in must have:

```blood examples/market/api/api.blood#RENTAL,PAYMENT
```

A rental plug-in can also have `terms`. The host asks before it calls it:

```blood examples/market/host/book.blood#terms
```

Make a function optional if the host can do its work without it. A new optional function does not break an old plug-in.

## Let the plug-in describe itself

The host does not know what a jet ski is, or that it needs a licence. The plug-in says so in its offer:

```blood examples/market/api/api.blood#Need,Offer
```

`needs` is the important field. When Ada wants a jet ski, the host shows the required fields to Ada and gives the values to
the plug-in. It does not know what they mean, so a new kind of rental needs no change in the host. The payment plug-ins do
the same with `method`.

## Who gives which value

Compare what a rental plug-in says, and what the payment plug-in gets:

```blood examples/market/api/api.blood#Charge,Payment
```

The rental plug-in gives `cents` and `what`. The host calculates `cents` itself, compares both, and writes the rest. If the
plug-in gave `seller`, it could take money with the name of a different plug-in. For each field, ask who must decide it, and
let only that side write it.

![The fields of Payment as a form between the host and a rental plug-in. The host writes key, seller, customer, fields and
cents. The rental plug-in writes only what, and the host checks the price that the rental plug-in asks against its own
cents.](pictures/who-writes.svg)

## A refusal is not an error

A plug-in can say "no" in two ways:

- **"No unit is free"** is a correct answer of a plug-in that works. It is a value: `Booked.Refused` with a reason for the
  customer.
- **A failed call** means that the plug-in is defective. The customer can do nothing about it, and the host writes it down.

Do not mix them. If a refusal were a failed call, the host could not know if it must repair something. For the same reason,
`Held` has a case of its own for an inventory that does not work:

```blood examples/market/api/api.blood#Held
```

## Ask two times, get one result

The inventory and the payment plug-ins get a `key`, which is the name of the booking. The same key holds one unit and pays
one time, also if the host asks again. A host that does not know if a payment occurred can then ask again, or give it back,
without harm. Decide this in the contract, because you cannot add it later without a new version.

## Try it

Write the types for a plug-in of your own as JSON first, with one good answer and one refusal. If the example needs an
explanation, change the names.

The next page removes Extism from the code of the plug-ins: [Make a kit](kit.md).
