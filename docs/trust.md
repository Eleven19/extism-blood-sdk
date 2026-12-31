# Trust

At the end of this page, you can say for each plug-in what it sees, what it can do, and what it could do wrong.

Assume that a stranger wrote each plug-in. Extism keeps it in its own memory. All other limits come from the functions that
you give it, and from the values that you put into its input.

## What each one sees

| | Rental | Inventory | Payment |
| --- | --- | --- | --- |
| Can ask the host for | `hold`, `charge` | Nothing | Nothing |
| Name of the customer | Yes | No | Yes |
| Fields such as `licence` | Its own | No | No |
| Card number, token or email | No | No | Its own |
| Key of the booking | No | Yes | Yes |
| Files, network | No | No | No |

The host does not give more than a plug-in needs. If the inventory does not get the name of Ada or Ben, it cannot lose it.

![Ada sends a name, a licence and a card to the host, which adds key and item. Each plug-in wears a mask behind the wall and
sees only its part: Rental gets name and licence with no card, Payment gets name, card and key with no licence, and Inventory
gets only key and item with no customer data.](pictures/who-sees.svg)

One value goes further than you possibly expect: the receipt goes back to the rental plug-in, and in this example it starts
with the name of the payment plug-in. Thus a video shop can know that you used PayPal. If that must stay secret, use a
receipt without a name.

## The host decides, and the plug-in asks

A rental plug-in says how much money it wants. The host does not believe it:

| The plug-in could | The host |
| --- | --- |
| Take more money | Compares it with the price of the offer, multiplied by the count |
| Take money without a unit | Declines a payment before `hold`, if the offer has stock |
| Take the units of another plug-in | Adds the id of the plug-in to the name of the item |
| Sell with a different name | Writes `seller` itself |
| Say "booked" without a payment | Accepts only the receipt that the payment gave |
| Change what your terminal shows | Prints control characters, and characters that change the order of a text, as `U+FFFD` |

The code for the first three is in [`Deal.hold`](shared.md#connect-them) and
[`Deal.charge`](failures.md#a-plug-in-that-others-use). A test for each of them is next to it:

```blood examples/market/host/book_tests.blood#declines a different price
```

## See what a module can ask

A Wasm module has a list of its imports, and it cannot use a function that is not in the list. This prints the functions of
the marketplace that a module imports:

```sh
python3 scripts/imports.py examples/market/dist/jetskis.wasm extism:host/user
```

It prints `charge hold`. For `videos`, it prints `charge`, and for the inventory, nothing. The host is also strict: a payment
plug-in that imports `hold` does not load.

## Limits

Each plug-in has a [time limit](failures.md#time), and can use 16 MiB of memory. HTTP is off for all of them.
[Limits](limits.md) says what Wasmtime does for you, and what it does not do.

## What is left

The host cannot know if a plug-in tells the truth. A rental plug-in can take the correct price and never give you a boat. Its
text can be a lie. For that, you need a contract with people, and not with JSON.

**Do not use this example for real cards.** The plug-ins keep nothing on a disk and send nothing, but the card number is in
the memory of the host and on your screen. Real card data has strict rules, and usually the number goes directly to the
payment company.

## Try it

Make a table such as the first one for an application of your own, before you write the contract. Each "Yes" needs a reason.

The next page is about time: [Change the contract](versions.md).
