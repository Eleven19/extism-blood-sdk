# Share one plug-in

At the end of this page, you know how a host lets many plug-ins use one plug-in, and how it keeps them apart.

Each rental plug-in could count its own units. But then each author writes that code again, and nobody can see the stock of
the complete marketplace. Here, one plug-in counts the units of all, so when Ada takes the last jet ski, Ben sees right away
that none is left.

## The list of plug-ins

The host reads which plug-ins there are from a file:

```json examples/market/market.json
```

A module can be there more than one time, with a different config. The list does not say who uses whom. The code of the host
decides that, because it is a question of trust.

## Open them

A plug-in gets only the functions that you give it when you open it. Only a rental plug-in gets `hold` and `charge`:

```blood examples/market/host/load.blood#Rental.open,Stockroom.open
```

If the inventory imports `hold`, it does not load. Thus a plug-in that others use cannot start a circle of calls.

After `open`, the host calls `register`, and checks the version, the functions and the id. `load` sets the limits that are
the same for all plug-ins:

```blood examples/market/host/load.blood#load
```

## Connect them

A booking is one call of `book`. One closure answers what the plug-in asks during that call:

```blood examples/market/host/book.blood#book
```

For `hold`, the closure calls the inventory:

```blood examples/market/host/book.blood#Deal.hold
```

The call of the inventory occurs while the call of the rental plug-in is still open. They are two plug-ins with two memories,
so this is safe. The host copies the bytes from one to the other.

## Keep them apart

![Sailboats and Jet skis both send sport to the host. The host sends sailboats/sport and jetskis/sport to one shared inventory
plug-in behind its wall. Videos has no stock and does not use the inventory.](pictures/one-inventory.svg)

The rental plug-in says only `sport`. The host makes the name of the item in the inventory:

```blood examples/market/host/load.blood#item
```

Thus two plug-ins can both have an offer `sport`, and one cannot take the units of the other. The host also permits `hold`
only for the offer of this booking.

## Why they are three values

`book` takes the rental plug-in, the inventory and the payment plug-in as three parameters with `mut`. A call changes a
plug-in, so the call of `book` changes the rental plug-in, and at the same time the closure changes the inventory.

If all three were fields of one struct, both would change the same value at the same time, and Blood refuses that. So keep
plug-ins that use each other in separate variables. The compiler then also proves that a plug-in never calls itself through
the host.

## Try it

Add one more plug-in that all rentals can use, such as a weather report for boats. It needs a type in `market.api`, a service
in `market.pdk`, one more function in `Rental.open`, and one more branch in the closure.

The next page is about plug-ins that all do the same job: [Select one of many](choices.md).
