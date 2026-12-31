# When a plug-in fails

At the end of this page, you know how a host undoes work that went through more than one plug-in.

A call of one plug-in works, or it fails. A booking has more steps. If the jet ski plug-in stops after the payment, the
customer paid and has no jet ski. No plug-in can repair that, because none of them sees all steps. The host does.

## Time

A rental plug-in waits while the inventory and the payment plug-in work. Its time limit includes their time, so it must be
larger than their limits together:

![Time bars from 0 to 5 seconds. The rental plug-in bar is 5 seconds wide, RENTAL_MS. Below it sit two 1-second bars,
SERVICE_MS: one for the inventory and one for the payment plug-in.](pictures/time.svg)

```blood examples/market/host/load.blood#RENTAL_MS,SERVICE_MS
```

With the same limit for all, a slow payment stops the rental plug-in also. The host could then not say which one of them is
slow.

## A plug-in that others use

If the payment plug-in fails, the rental plug-in must not fail with it. The closure of the host gives it an answer instead,
`Unavailable`:

```blood examples/market/host/book.blood#Deal.charge
```

Look at the line `deal.add(.Paid)`. It is before the call. If the payment plug-in is too slow, nobody knows if it kept the
payment. So the host writes down each step before it starts, and not after it is ready.

## Undo

The booking is good only if the rental plug-in returns the receipt that the payment gave. In each other case, the host goes
back through its recorded steps — `Held`, then `Paid` — and undoes them, the last one first: `refund` for `Paid`, then
`release` for `Held`. If an undo call fails, the host returns `Stuck` with the key and the steps that remain.

![The payment plug-in kept the money and sleeps. The host reads its steps list from last to first: first it calls refund(key)
on the payment plug-in, and then it calls release(key) on the inventory.](pictures/undo.svg)

```blood examples/market/host/book.blood#Deal.undo
```

This is safe because of the [key](contract.md#ask-two-times-get-one-result). `refund` for a key that did not pay gives 0, and
is not an error. Thus the host can undo a step that perhaps did not occur.

This test has a payment plug-in that keeps the payment, and then does not come back:

```blood examples/market/host/book_tests.blood#gives the money back if a slow payment was kept
```

## When the undo fails

`refund` can also fail. The host then has no safe way to continue, and it says so:

```blood examples/market/host/book.blood#Outcome,Step
```

`Stuck` has the key and the steps. A person must look at the booking. Do not hide such a case, and do not try it again
without end.

## What ends with the program

The inventory and the payments are variables of the plug-ins. They are in memory, and end with the program. If the program
stops in the middle of a booking, nobody undoes it. That is good enough for an example.

A real application writes the key and each step to a disk before it does the step, and looks at them at the next start. A
real payment plug-in gives the key to the payment company, which then knows that two requests are one payment.

## Try it

Write `market.pdk.charge` before `market.pdk.hold` in `jetskis`, build it, and run `market-check`. It tells you what is
wrong.

The next page asks what each plug-in can see: [Trust](trust.md).
