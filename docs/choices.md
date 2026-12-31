# Select one of many

At the end of this page, you know how to offer many plug-ins for the same job, and how one module can be more than one
plug-in.

There is one inventory, and the host selects it. There are seven ways to pay, and customers such as Ada and Ben select one.
For the rental plug-in, both look the same: it asks the host, and gets an answer.

## One contract for all

Each payment plug-in has the same functions. The function `method` says what the customer must give:

```blood examples/market/api/api.blood#Method,Paid
```

PayPal needs an email address, and a card needs a number. The host does not know that. It shows the names to the customer,
and gives the values to the plug-in that the customer selected.

## A new way to pay

This is the complete code of the PayPal plug-in. It is a simulation, and has no connection to PayPal:

```blood examples/market/paypal/paypal.blood
```

The author writes only the check of the fields. The kit does the rest, and it is the same for all ways to pay: `run_pay`
keeps the receipt of each key, and `run_refund` gives the money back one time.

To add a way to pay, write such a plug-in, and add a line to `payments` in `market.json`. No rental plug-in changes, and the
host is the same file.

## One module, four cards

![One module card.wasm combines with four configs — visa, mastercard, amex and discover — to open four separate plug-ins: Visa,
Mastercard, Amex and Discover, each in its own room behind the wall.](pictures/one-module.svg)

A Visa card and a Discover card are different only in their numbers. Thus the plug-in `card` reads those from its config:

```blood examples/market/card/card.blood#Brand,brand,check
```

`market.json` has the module four times, each time with another config:

```json examples/market/market.json
```

The host opens it four times. Each one has its own memory, variables and id. To the host, these are four plug-ins. A plug-in
is a module **and** its config.

If a value is not in the config, the plug-in cannot work. It then stops with an error, and does not decline each payment. The
program says at the start which plug-in it does not use, and why.

## When to use which

| You want | Then |
| --- | --- |
| The same job, with other values | One module, and a config for each |
| The same job, done differently | One contract, and a module for each |
| Data that all others share | [One plug-in for all](shared.md) |

## Try it

Add a card of your own to `market.json`, with its first digits and a test number. You do not have to build anything. The last
digit of the number must be correct, because the plug-in checks it.

The next page is about failures: [When a plug-in fails](failures.md).
