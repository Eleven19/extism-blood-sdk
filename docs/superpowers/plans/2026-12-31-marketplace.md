# Marketplace of Plug-ins Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An example application of eight plug-in modules that use each other through a host, and eleven guides that explain it.

**Architecture:** `market.api` has the contract as types with JSON. `market.pdk` is a kit on top of `extism_pdk`, so plug-ins have no Extism in their code. `market.host` opens the plug-ins of `market.json` and answers `hold` and `charge` of a rental with the inventory and with the payment plug-in of the customer. It undoes a booking that fails.

**Tech Stack:** Blood 0.0.28, extism-blood-sdk (this repository), extism-blood-pdk `v0.3.0`, `wasm-ld` from LLVM 22, Bash.

**Spec:** [`docs/superpowers/specs/2026-12-31-marketplace-design.md`](../specs/2026-12-31-marketplace-design.md)

## Global Constraints

- No change in `core`, except a new test. No change in the PDK repository.
- `extism_pdk` is `Dep { name: "extism_pdk", source: .Git { url: "https://github.com/Eleven19/extism-blood-pdk.git", tag: "v0.3.0" }, caps: [], allow_ffi: true }`. Only `market.pdk` and the plug-in of `examples/hello` have it.
- A plug-in of the marketplace depends only on `market.api` and `market.pdk`. Its `.blood` files do not contain `extism`.
- Time limits: rental plug-ins 5000 ms, inventory and payment plug-ins 1000 ms. Memory: 256 pages for each. No allowed hosts.
- Money is `u64`, in cents. The program prints `250.00`.
- All payments are simulations. Each payment plug-in and the guides say this. Only these public test numbers: `4242424242424242`, `5555555555554444`, `378282246310005`, `6011111111111117`.
- Cards: Visa `4`, 16 digits. Mastercard `51-55,2221-2720`, 16. American Express `34,37`, 15. Discover `6011,644-649,65`, 16.
- Text in Simplified Technical English. Lines of prose have at most 130 characters.
- Each block of code in a guide comes from a file that a test compiles or runs.
- Commits: author and committer `Damian Reeves <957246+DamianReeves@users.noreply.github.com>`. No AI attribution.
- Work on the branch `feat/marketplace`. Damian approved commits and pushes of this branch. A pull request, merge, tag or release needs a new approval.
- `blood check`, `blood lint` (0 findings) and `blood test` pass at the end of each task.

## Review Focus

- `book jetskis/sport 18446744073709551615 Ada visa ...`, or a count of 0: a refusal, and not a stop of the host by an overflow. (Task 7)
- A plug-in returns text with control characters, such as an escape sequence for the terminal: the program does not print them. (Task 8)
- A rental returns `Done` without a payment, or with a receipt of its own: the booking is refused, and nothing stays held. (Task 7)
- A payment plug-in is too slow, but it kept the payment: the host refunds it. (Task 7)
- `market.json` has an unknown field, a file that does not exist, or the same id two times: a message that names the entry. (Task 6)

## Files

| File | Contents |
|---|---|
| `examples/hello/plugin/`, `examples/hello/host/` | The smallest pair |
| `examples/market/api/api.blood` | The contract |
| `examples/market/pdk/{services,layers,run,payments}.blood`, `imports.c` | The kit |
| `examples/market/{sailboats,jetskis,videos,inventory,card,applepay,googlepay,paypal}/` | Plug-ins, each with `NAME.blood`, `NAME_tests.blood`, `package.blood` |
| `examples/market/host/{plan,load,book,errors}.blood` | The host library |
| `examples/market/host/fixtures_tests.blood` | Modules in the text format for the tests |
| `examples/market/program/market.blood` | The command line |
| `examples/market/testing/check.blood` | `market-check` |
| `examples/market/market.json` | The list of plug-ins, with paths to `examples/market/dist/`, which Git ignores |
| `docs/kayaks/{kayaks.blood,package.blood}` | The plug-in that the reader writes. Not a member of the workspace |
| `scripts/market.sh` | Builds and runs all of this |
| `docs/{pair,marketplace,contract,kit,rental,shared,choices,failures,trust,versions,components}.md` | The guides |

---

### Task 1: A call from plug-in to plug-in, and the smallest pair

**Files:** Modify `core/host_tests.blood`, `workspace.blood`, `package.lock`. Create `examples/hello/plugin/{package.blood,hello_plugin.blood,hello_plugin_tests.blood}`, `examples/hello/host/{package.blood,hello_host.blood}`, `scripts/market.sh`.

**Interfaces:**
- Produces: packages `hello_plugin` (exports `hello`) and `hello_host` (`hello_host MODULE NAME`). `scripts/market.sh` with the functions `fail`, `build_plugin PACKAGE` (writes `$work/PACKAGE.wasm`) and `build_program ENTRY NAME`.

- [ ] **Step 1: Write the test in `core/host_tests.blood`.** It tests behavior that exists, so it passes at once. To see it fail, change the expected text one time.

```blood
test "lets one plug-in use another one" {
    provide { Live, std.Log.Null } {
        let inner = shouter()?
        defer Plugin.close(move inner)
        let outer = shouter()?
        defer Plugin.close(move outer)
        let steps: Vec<str> = []
        let out = outer.call_with("run", std.bytes.of_str("hi"), { c =>
            steps.push("outer")
            inner.call_with("run", c.bytes()?, { d => steps.push("inner"); "<${d.text()?}>" })?
        })?
        assert std.text.from_utf8(out)? == "<hi>"
        assert steps == ["outer", "inner"]
        let failed: bool = try {
            let _ = outer.call_with("run", [], { c => inner.call_with("run", c.bytes()?, { _d => if true { fail Mine.No }; "x" })? })?
            false
        } catch { Mine.No => true, _ => ? }
        assert failed
        assert outer.call_with("run", std.bytes.of_str("ok"), { c => c.bytes()? })? == std.bytes.of_str("ok").to_vec()
    }
}
```

- [ ] **Step 2: Run** `blood test extism`. Expected: all pass, one more than before.
- [ ] **Step 3: Write `hello_plugin_tests.blood`** with `extism_pdk.Host.Capture("Ada")`: `run() == 0` and the output `Hello, Ada!`. Run it. Expected: refused, `run` is not bound.
- [ ] **Step 4: Write `hello_plugin.blood`** with `run_text`, and `hello_host.blood` with `Manifest.file`, `Plugin.open`, `call_text("hello", name)`. Add both folders to `workspace.blood`, and run `blood pkg lock`.
- [ ] **Step 5: Write `scripts/market.sh`**, in the style of `scripts/acceptance.sh`: it builds both, runs `hello_host hello_plugin.wasm Ada`, and compares with `Hello, Ada!`.
- [ ] **Step 6: Run** `scripts/market.sh && scripts/readme_test.sh && blood lint`. Expected: `ok: hello`, the four lines of `readme_test.sh`, 0 findings. This proves that the new Git dependency does not change the installation of `extism`.
- [ ] **Step 7: Commit** `test: call one plug-in from another`, then `docs: add a plug-in and its host in one workspace`.

### Task 2: The contract

**Files:** Create `examples/market/api/{package.blood,api.blood,api_tests.blood}`.

**Interfaces:**
- Produces, all `pub`, with `@derive(std.Json, Eq, Show)` (and `Copy` where lint asks for it). A scratch test compiled these:

```blood
namespace market.api

pub const VERSION: u32 = 1

pub struct Registration { pub api: u32, pub id: str, pub title: str }
pub struct Need { pub name: str, pub example: str }

pub struct Offer { pub id: str, pub title: str, pub cents: u64, pub unit: str, pub stock: Option<u64> = .None, pub needs: Vec<Need> = [] }
pub struct Order { pub offer: str, pub count: u64, pub customer: str, pub fields: Map<str, str> = Map.new<str, str>() }
pub struct Booking { pub text: str, pub receipt: str }
pub enum Booked { Done { booking: Booking }, Refused { reason: str } }

pub struct Hold { pub offer: str }
pub enum Held { Ok, None, Unavailable }
pub struct Charge { pub cents: u64, pub what: str }
pub enum Paid { Ok { receipt: str }, Declined { reason: str }, Unavailable }

pub struct Stock { pub item: str, pub units: u64 }
pub struct Take { pub key: str, pub item: str }
pub struct Release { pub key: str }
pub struct Released { pub units: u64 }

pub struct Method { pub needs: Vec<Need> = [] }
pub struct Payment { pub key: str, pub seller: str, pub customer: str, pub cents: u64, pub what: str, pub fields: Map<str, str> = Map.new<str, str>() }
pub struct Refund { pub key: str }
pub struct Refunded { pub cents: u64 }
```

- Also the lists of required functions: `pub const RENTAL: [str]` = `register`, `offers`, `book`. `INVENTORY` = `register`, `stock`, `take`, `release`, `left`. `PAYMENT` = `register`, `method`, `pay`, `refund`. If Blood does not permit a constant list, use a function.

- [ ] **Step 1: Write `api_tests.blood`** with these assertions:
  - The JSON text of `Offer { id: "a", title: "b", cents: 5, unit: "day" }` is `{"id":"a","title":"b","cents":5,"unit":"day","stock":null,"needs":[]}`.
  - `Paid.Ok { receipt: "r" }` is `{"Ok":{"receipt":"r"}}`, `Paid.Unavailable` is `"Unavailable"`.
  - An `Offer` without `stock` and `needs`, and with a field `new`, decodes. `stock` is `.None`, `needs` is empty.
  - `{"Later":{"x":1}}` does not decode to `Paid`.
- [ ] **Step 2: Run** `blood test market.api`. Expected: refused, the types are not bound.
- [ ] **Step 3: Write `api.blood`**, with a `///` comment for each type and field. Add the member to the workspace.
- [ ] **Step 4: Run** `blood test market.api && blood lint`. Expected: pass, 0 findings.
- [ ] **Step 5: Commit** `feat: add the contract of the marketplace`.

### Task 3: The kit

**Files:** Create `examples/market/pdk/{package.blood,imports.c,services.blood,layers.blood,run.blood,payments.blood,run_tests.blood,payments_tests.blood}`.

**Interfaces:**
- Consumes: `market.api`, `extism_pdk` (`Host`, `Config`, `Vars`, `Kernel`, `store_text`, `take_text`, `free_block`, `run_json`, `run_text`).
- Produces, in `namespace market.pdk`. A scratch test compiled the services, the layers and `run_book`:

```blood
pub service Inventory { fn hold(offer: str) -> market.api.Held; }
pub service Payments { fn charge(charge: market.api.Charge) -> market.api.Paid; }
pub service Settings { fn get(name: str) -> Option<str>; }
pub service Store { fn get(key: str) -> Option<str>; fn set(key: str, value: str); fn remove(key: str); }

pub layer Live = { extism_pdk.Live, Imports, Inventory.Market, Payments.Market, Settings.Market, Store.Market }
pub layer Inventory.Fake(answer: market.api.Held)
pub layer Payments.Fake(answer: fn(move market.api.Charge) -> market.api.Paid)
pub layer Settings.Fake(values: [(str, str)])
pub layer Store.Fake

pub fn run_register(id: str, title: str) -> i32
pub fn run_offers(offers: [market.api.Offer]) -> i32
pub fn run_book<E: Show>(body: market.api.Order -> Result<market.api.Booking, E>) -> i32
pub fn run_terms<E: Show>(body: str -> Result<str, E>) -> i32
pub fn run_json<In: std.Json, Out: std.Json>(body: In -> Out) -> i32
pub fn run_method(needs: [market.api.Need]) -> i32
pub fn run_pay<E: Show>(id: str, check: market.api.Payment -> Result<(), E>) -> i32
pub fn run_refund() -> i32
```

- Each `run_*` function `needs { extism_pdk.Host }`; `run_pay` and `run_refund` also need `Store`. A plug-in in the workspace does not name that service, because `provide { market.pdk.Live }` gives it.
- `imports.c` is the file of `extism-blood-pdk/examples/loud/imports.c` with `HOST_FN(uint64_t, hold, (uint64_t input), (input))` and the same for `charge`. The package has `ffi: Ffi { symbols: ["host_*"], common: Link { c_sources: ["imports.c"] } }`.
- An answer of the host that does not decode is `Held.Unavailable` or `Paid.Unavailable`.
- `run_book`: a failure becomes `Booked.Refused` with its `Show` text, and the exit code is 0. Input that is not an `Order` is an error of the plug-in.
- `run_pay`: a kept key gives its receipt and does not call `check`. A failure of `check` becomes `Paid.Declined`, and keeps nothing. The receipts are `ID-1`, `ID-2`. After a refund, the key is free again, but its number is not used again.

- [ ] **Step 1: Write the tests**, with `extism_pdk.Host.Capture(INPUT)` and `Store.Fake`:
  - `run_book` with a body that fails with a type whose text is `no licence`: exit code 0, output `{"Refused":{"reason":"no licence"}}`.
  - `run_book` with the input `{}`: exit code 1, `Captured.last_error()` starts with `the input is not valid`.
  - `run_pay("visa", ..)` two times with the key `b-1`: both `{"Ok":{"receipt":"visa-1"}}`, and `check` ran one time. Then the key `b-2`: `visa-2`.
  - `run_pay` with a failure: `{"Declined":{"reason":"..."}}`, and a later correct payment with the same key gives `visa-1`.
  - `run_refund` for `b-1` with 500 cents: `{"cents":500}`. The second time, and for an unknown key: `{"cents":0}`.
- [ ] **Step 2: Run** `blood test market.pdk`. Expected: refused, not bound.
- [ ] **Step 3: Write the kit.**
- [ ] **Step 4: Run** `blood test market.pdk && blood lint`. Expected: pass.
- [ ] **Step 5: Commit** `feat: add a plug-in kit for the marketplace`.

### Task 4: Three rental plug-ins

**Files:** Create `examples/market/{sailboats,jetskis,videos}/{package.blood,NAME.blood,NAME_tests.blood}`.

**Interfaces:**
- Consumes: `market.api`, `market.pdk`.
- Produces: `sailboats.wasm`, `jetskis.wasm`, `videos.wasm`, with the exports `register`, `offers`, `book`. `sailboats` also has `terms`.

| Plug-in | Offers: id, title, cents, unit, stock | Needs | Text of a booking |
|---|---|---|---|
| `sailboats`, "Sailboats" | `day-sailer`, `Day sailer, 6 m`, 25000, `day`, 2. `cruiser`, `Cruiser, 11 m`, 90000, `day`, 1 | | `Day sailer, 6 m, 2 days` |
| `jetskis`, "Jet skis" | `sport`, `Sport jet ski`, 9000, `hour`, 1 | `licence`, example `NO-123` | `Sport jet ski, 2 hours` |
| `videos`, "Videos" | `night-tide`, `Night Tide`, 400, `night`, none | | `Night Tide, 1 night. Your code is VIDEOS-visa-1` |

Failures, as `Show` text: `there is no such offer`, `a licence is necessary`, `no unit is free`, `the inventory does not answer`, `the payment does not work`, and for a declined payment the reason of the payment plug-in. A failure that occurs before `charge` must not call `charge`. The order is: offer, fields, `hold`, `charge`.

- [ ] **Step 1: Write the tests** of `book` for each plug-in, with the `Fake` layers. For `sailboats`:

```blood
test "books a boat" {
    provide { market.pdk.Inventory.Fake(market.api.Held.Ok), market.pdk.Payments.Fake({ move c => market.api.Paid.Ok { receipt: "r-${c.cents}" } }) } {
        let booking = book(market.api.Order { offer: "day-sailer", count: 2, customer: "Ada" })?
        assert booking == market.api.Booking { text: "Day sailer, 6 m, 2 days", receipt: "r-50000" }
    }
}
```

  Also: `Held.None` fails with `no unit is free` and does not call `charge` (the fake stops the test); `Declined` gives its reason; an unknown offer; `jetskis` without `licence`; `videos` never calls `hold`; count 1 gives `1 day`; `terms` of an unknown offer fails.
- [ ] **Step 2: Run** `blood test`. Expected: refused, not bound.
- [ ] **Step 3: Write the plug-ins.** Each exported function is one line, such as `pub fn export_book() -> i32 { provide { market.pdk.Live } { market.pdk.run_book({ order => try book(order) }) } }`.
- [ ] **Step 4: Add them to `scripts/market.sh`.** After the build, check the imports from `extism:host/user`: `hold` and `charge` for `sailboats` and `jetskis`, only `charge` for `videos`. `videos.wasm` must not contain the import `hold`. Use `wasm-objdump` if it is there, or `scripts/imports.py`, which reads the import section with the Python standard library.
- [ ] **Step 5: Run** `blood test && scripts/market.sh`. Expected: pass, `ok: imports`.
- [ ] **Step 6: Commit** `feat: add three rental plug-ins`.

### Task 5: The inventory and the payment plug-ins

**Files:** Create `examples/market/{inventory,card,applepay,googlepay,paypal}/{package.blood,NAME.blood,NAME_tests.blood}`.

**Interfaces:**
- Consumes: `market.pdk.Store`, `Settings`, `run_json`, `run_pay`, `run_refund`, `run_method`.
- Produces: `inventory.wasm` (`register`, `stock`, `take`, `release`, `left`) and four payment modules (`register`, `method`, `pay`, `refund`).
- `left` takes a list of items and returns a list of numbers in the same order. An unknown item has 0.
- `take` for an unknown item, or without a free unit, is `Held.None`. The same key takes one unit. A key that already holds a different item is `Held.None`.
- `stock` sets the total. It does not change what is held.
- `card` reads `id`, `title`, `prefixes` and `digits` from `Settings`. Without one of them, `register` returns an error that names it.

| Plug-in | Id, title | Need | Refuses with |
|---|---|---|---|
| `card` | from the config | `number`, example from the config key `example` | `a card number is necessary`, `this is not a Visa card`, `the card number is not correct` (wrong length, not a digit, or the Luhn check) |
| `applepay` | `applepay`, `Apple Pay` | `token`, `apple-test-token` | `an Apple Pay token is necessary` (it must start with `apple-`) |
| `googlepay` | `googlepay`, `Google Pay` | `token`, `google-test-token` | `a Google Pay token is necessary` (it must start with `google-`) |
| `paypal` | `paypal`, `PayPal` | `email`, `ada@example.com` | `an email address is necessary` (text on both sides of one `@`) |

- [ ] **Step 1: Write the tests:**
  - Inventory with stock 1: `take` with key `a` is `Ok`, again `Ok`, `left` is 0, key `b` is `None`, `release a` is 1, again 0, key `b` is `Ok`.
  - `has_prefix(number: str, prefixes: str) -> bool`, for each card: the four test numbers match only their own card. Limits: `2221` and `2720` yes, `2220` and `2721` no; `644` and `649` yes, `643` no; an empty number and `6` no.
  - `luhn(number: str) -> bool`: the four test numbers yes, `4242424242424241` no.
  - The refusals of the table. A refusal never contains the card number.
- [ ] **Step 2: Run** `blood test`. Expected: refused, not bound.
- [ ] **Step 3: Write the plug-ins.** A range compares as many digits as its first end has.
- [ ] **Step 4: Run** `blood test && blood lint`. Expected: pass.
- [ ] **Step 5: Commit** `feat: add an inventory and four payment plug-ins`.

### Task 6: The host: the list of plug-ins

**Files:** Create `examples/market/host/{package.blood,errors.blood,plan.blood,load.blood,fixtures_tests.blood,plan_tests.blood,load_tests.blood}`.

**Interfaces:**
- Consumes: `extism.{Manifest,Plugin,HostFn,Wasmtime,Http}`, `market.api`.
- Produces, in `namespace market.host`:

```blood
pub struct Plug { pub module: str, pub config: Map<str, str> = Map.new<str, str>() }
pub struct Plan { pub inventory: Plug, pub rentals: Vec<Plug>, pub payments: Vec<Plug> }
pub fn Plan.read(path: str) -> Plan needs { std.sys.Fs } fails { NoPlan }        // makes each path relative to the file

pub linear struct Rental { pub about: Registration, pub offers: Vec<Offer>, priv plugin: extism.Plugin }
pub linear struct Method { pub about: Registration, pub needs: Vec<Need>, priv plugin: extism.Plugin }
pub linear struct Stockroom { pub about: Registration, priv plugin: extism.Plugin }
pub fn Rental.open(move manifest: extism.Manifest) -> Rental fails { NotUsed }       // and Method.open, Stockroom.open, *.close

pub linear struct Rentals { pub all: Vec<Rental> }                                  // and Methods, *.close
pub fn Rentals.add(mut rentals: Rentals, mut stockroom: Stockroom, move manifest: extism.Manifest) fails { NotUsed }
pub fn Methods.add(mut methods: Methods, move manifest: extism.Manifest) fails { NotUsed }

pub enum NotUsed { NotLoaded { message: str }, NoFunction { name: str }, Version { api: u32 }, BadId { id: str }, SameId { id: str }, BadOffer { offer: str, problem: str }, Defective { message: str } }
pub struct NoPlan { pub message: str }
```

- `open` sets the limits of Global Constraints and removes allowed hosts. Only rental plug-ins get `HostFn.block("hold")` and `HostFn.block("charge")`.
- An id has 1 to 40 characters from `a-z`, `0-9` and `-`. A valid offer has such an id, a title, `cents` from 1 to 100 000 000, a unit, and an id that no other offer of the plug-in has.
- `NotUsed` implements `Show` with a sentence for people, such as `it uses version 2 of the contract, and this marketplace accepts 1`.

- [ ] **Step 1: Write `fixtures_tests.blood`:** `fn module(functions: [Fake]) -> str`, with `struct Fake { name: str, calls: Vec<(str, str)> = [], output: str = "", spin: bool = false }`. It makes a module in the text format. Each function calls the host functions in `calls` with constant text, then sets `output`, or loops without end if `spin` is true. To make a block, the module calls `alloc`, and `store_u8` for each byte of a `data` segment. It uses the imports of `ENV` in `core/fixtures_tests.blood`.
- [ ] **Step 2: Write the tests:**
  - A correct rental opens: its `about` and `offers` are those of the module.
  - Each case of `NotUsed` has a module that gives it: text that is not Wasm; no `book`; `api` 2; the ids `""`, `A b`, `a/b`; two offers with the same id; `cents` 0; `register` that returns `x`; `register` that has no end gives `Defective` after 5 s at most.
  - A payment module that imports `charge` gives `NotLoaded`.
  - `Rentals.add` of the same id two times gives `SameId`, and the first one still works.
  - `Plan.read` with `std.sys` in memory: a path relative to the file; an unknown field, an empty `payments`, and a missing file each give `NoPlan` with the path of the file.
- [ ] **Step 3: Run** `blood test market.host`. Expected: refused, not bound.
- [ ] **Step 4: Write the code.** `Plan` uses `@std.Json(deny_unknown_fields)`.
- [ ] **Step 5: Run** `blood test market.host`, also with `--asan`. Expected: pass.
- [ ] **Step 6: Commit** `feat: load the plug-ins of the marketplace`.

### Task 7: The host: a booking, and how to undo it

**Files:** Create `examples/market/host/{book.blood,book_tests.blood}`.

**Interfaces:**
- Consumes: Task 6.
- Produces:

```blood
pub struct Wish { pub key: str, pub offer: str, pub count: u64, pub customer: str, pub fields: Map<str, str>, pub payment: Map<str, str> }
pub enum Outcome {
    Booked { booking: market.api.Booking, cents: u64 }
    Refused { reason: str }
    /// The plug-in is defective. The host undid all steps.
    Failed { plugin: str, message: str }
    /// The host could not undo these steps. A person must look at the key.
    Stuck { key: str, steps: Vec<Step> }
}
pub enum Step { Held, Paid }
pub fn book(mut rental: Rental, mut stockroom: Stockroom, mut method: Method, wish: Wish) -> Outcome
pub fn give_back(mut stockroom: Stockroom, key: str) -> u64 fails { extism.CallError, std.json.Bad }
pub fn left(mut stockroom: Stockroom, items: [str]) -> Vec<u64> fails { extism.CallError, std.json.Bad }
pub fn terms(mut rental: Rental, offer: str) -> Option<str> fails { extism.CallError }   // .None if there is no `terms`
priv fn price(offer: market.api.Offer, count: u64) -> Option<u64>                        // .None for 0 or an overflow
```

- The three plug-ins are separate parameters, because Blood refuses two changes in one struct at the same time.
- An item in the inventory is `RENTAL/OFFER`. The key goes to the inventory and to the payment plug-in without a change.
- The closure adds `Step.Held` before it calls `take`, and `Step.Paid` before it calls `pay`. Undo goes from the last step to the first, and tries all steps.
- `Booked` only if: the plug-in returned `Done`, `pay` returned `Ok`, and the receipt is the same. `Done` without this is `Failed`.
- `Failed.plugin` is the id of the plug-in that failed. If the payment plug-in stops, the rental gets `Unavailable` and usually refuses. Then the outcome is `Refused`.

- [ ] **Step 1: Write the tests.** Use the fixture for the rental, and small stateful modules for the inventory and the payment. The simplest way is one variable: `take` writes `held`, `release` clears it, `left` returns what is there. After each test, check that nothing is held and nothing is paid.

| Test | Rental does | Expected |
|---|---|---|
| books | `hold`, `charge` 18000, `Done` with the receipt | `Booked`, 18000 |
| other price | `charge` 1 | the rental gets `Declined`, and `pay` does not run |
| charge without hold, with stock | `charge` | the rental gets `Declined` |
| hold for a different offer | `hold other` | the rental gets `None`, and `take` does not run |
| done without a payment | `Done` | `Failed`, released |
| a receipt of its own | `charge`, `Done` with `mine-1` | `Failed`, refunded, released |
| refuses after the payment | `charge`, `Refused` | `Refused`, refunded, released |
| stops after the payment | `charge`, then a trap | `Failed`, refunded, released |
| too slow after the payment | `charge`, then no end | `Failed`, refunded, released |
| slow payment that was kept | `pay` keeps the payment, then has no end | `Refused`, refunded, released |
| two charges | `charge` two times | one payment |
| refund fails | `Refused` after the payment, `refund` traps | `Stuck`, `[Paid]`, and the unit is released |
| count 0, and `std.u64.MAX` | not called | `Refused` with `the count is not possible` |

- [ ] **Step 2: Run** `blood test market.host`. Expected: refused, `book` is not bound.
- [ ] **Step 3: Write `book.blood`.**
- [ ] **Step 4: Run** `blood test market.host`, also with `--asan` and `--tsan`. Expected: pass. Tests that wait for a time limit run at the same time as others, and the package takes less than 30 s.
- [ ] **Step 5: Commit** `feat: book across plug-ins, and undo a booking that fails`.

### Task 8: The program

**Files:** Create `examples/market/program/{package.blood,market.blood,market_tests.blood}`, `examples/market/market.json`. Modify `.gitignore`, `scripts/market.sh`.

**Interfaces:**
- Consumes: `market.host`.
- Produces: `market PLAN`, which reads commands from the standard input: `offers`, `methods`, `terms OFFER`, `book OFFER COUNT CUSTOMER METHOD [FIELD=VALUE]...`, `return KEY`, `help`, `quit`.

```blood
pub enum Command { Offers, Methods, Terms { offer: str }, Book { offer: str, count: u64, customer: str, method: str, fields: Map<str, str>, payment: Map<str, str> }, Return { key: str }, Help, Quit, Nothing }
pub fn parse(line: str) -> Command fails { Usage }
fn money(cents: u64) -> str        // 25000 is "250.00", 5 is "0.05"
fn printable(text: str) -> str     // each control character becomes U+FFFD
```

- Keys are `b-1`, `b-2`. Double quotes keep spaces together: `"Ada Lovelace"`. A line that starts with `#` does nothing.
- The prompt `> ` is there only if the standard input is a terminal (`std.sys.Stdio.is_tty(0)`).
- `market.json` has all plug-ins: the inventory, 3 rentals, 4 cards, Apple Pay, Google Pay, PayPal.
- The end of the input is the same as `quit`. The exit status is 0, or 1 if the marketplace did not start.

- [ ] **Step 1: Write the tests** for `parse` (a booking with `licence=NO-123 pay.number=4242424242424242`: the number is only in `payment`, without `pay.`; a field without `=`; a field two times; quotes that do not end; `count` that is not a number), `money`, and `printable("a\u{1b}[31mb\n")`.
- [ ] **Step 2: Run** `blood test market`. Expected: refused, not bound.
- [ ] **Step 3: Write the program.** Print all text of plug-ins through `printable`. Read lines with `std.io.StdinLineReader`.
- [ ] **Step 4: Add a session to `scripts/market.sh`.** Copy `market.json` with the finished modules, add a file that is not Wasm as a fourth rental, give the program these commands, and compare the complete output:

```text
offers
methods
book jetskis/sport 2 Ada visa pay.number=4242424242424242
book jetskis/sport 2 Ada visa licence=NO-123 pay.number=6011111111111117
book jetskis/sport 2 Ada discover licence=NO-123 pay.number=6011111111111117
book jetskis/sport 1 Ben paypal licence=NO-456 pay.email=ben@example.com
return b-3
book jetskis/sport 1 Ben paypal licence=NO-456 pay.email=ben@example.com
book videos/night-tide 1 Cy applepay pay.token=apple-test-token
terms sailboats/day-sailer
terms videos/night-tide
```

  In order: `refused: a licence is necessary`; `refused: this is not a Visa card`; `booked b-3: Sport jet ski, 2 hours, 180.00, receipt discover-1`; `refused: no unit is free`; `returned`; `booked b-5: Sport jet ski, 1 hour, 90.00, receipt paypal-1`; `booked b-6: Night Tide, 1 night. Your code is VIDEOS-applepay-1, 4.00, receipt applepay-1`. The standard error names the bad file one time, and the other plug-ins work. The second refusal proves that a declined payment releases the unit.
- [ ] **Step 5: Run** `scripts/market.sh`. Expected: `ok: the session`.
- [ ] **Step 6: Commit** `feat: add the marketplace program`.

### Task 9: The contract check

**Files:** Create `examples/market/testing/{package.blood,check.blood,check_tests.blood}`. Modify `scripts/market.sh`.

**Interfaces:**
- Consumes: `market.host.{Rental,Method,Stockroom}.open`, `market.api`.
- Produces: `market-check MODULE [NAME=VALUE]...`, where the pairs are the config. `pub fn problems(wasm: [u8], config: Map<str, str>) -> Vec<str>`. The kind comes from the exports: `book`, `pay` or `take`. The program prints one line for each problem and has the exit status 1, or prints `ok: ID obeys version 1 of the contract`.

- [ ] **Step 1: Write the tests** with the fixture modules of the host. If a test cannot use tests of another package, move `module` into `market.testing` as a public function, and let the host tests have a copy of what they need. A correct rental has no problem. These each give a problem that names the function: a rental that books an unknown offer; that books after `Declined`; that charges a different price; that books without a needed field; a payment that gives a new receipt for the same key; a payment that pays without its need; a refund that gives the cents two times; an inventory that ignores a key.
- [ ] **Step 2: Run** `blood test market.testing`. Expected: refused, not bound.
- [ ] **Step 3: Write the check**, as the section "The contract check" of the spec says.
- [ ] **Step 4: Run it in `scripts/market.sh`** for all plug-ins of `market.json`, with their config. Expected: 11 lines with `ok:`.
- [ ] **Step 5: Commit** `feat: check a plug-in against the contract`.

### Task 10: A new plug-in without a new host, and CI

**Files:** Create `docs/kayaks/{package.blood,kayaks.blood}`. Modify `scripts/market.sh`, `.github/workflows/ci.yml`.

- [ ] **Step 1: Write `kayaks`:** one offer, `river`, `River kayak`, 1500, `hour`, stock 4, booking text `River kayak, 3 hours`.
- [ ] **Step 2: Add the test to `scripts/market.sh`:** keep the SHA-256 of the program `market`. Copy the repository with `git ls-files`, as `scripts/readme_test.sh` does. Follow the guide: copy the folder to `examples/market/kayaks`, add the member to the workspace, build the module, and add its line to `market.json`. Use the program from before. `offers` shows `kayaks/river`, and `book kayaks/river 3 Ada visa pay.number=4242424242424242` gives `booked b-1: River kayak, 3 hours, 45.00, receipt visa-1`. The SHA-256 of the program is the same.
- [ ] **Step 3: Add `scripts/market.sh` to CI**, after `scripts/acceptance.sh`. `docs/kayaks` is not a member, so the script also runs `blood lint` in the copy.
- [ ] **Step 4: Run** `scripts/market.sh` and `shellcheck scripts/*.sh`. Expected: all lines `ok:`, no findings, less than 2 minutes.
- [ ] **Step 5: Commit and push** `ci: run the marketplace`. Check the CI run on both systems.

### Task 11: The guides, part 1

**Files:** Create `docs/{pair,marketplace,contract,kit,rental,shared}.md`. Modify `site/pages.blood` (section "Build an application", after "Guides"), and the site tests for it.

Each guide: one idea, at most 130 lines, starts with what the reader can do at the end, links to the next one, and takes its code from the example files. If the site cannot include JSON, C or a complete `package.blood`, extend the include in `site/` with a test first.

| Page | It must say |
|---|---|
| `pair` "A plug-in and its host" | Both packages in one workspace. Which one needs `extism_pdk` and which one `extism`. Build, run, test |
| `marketplace` "The marketplace" | A session. The map of 13 packages. Which plug-in uses which. All payments are simulations |
| `contract` "Design a contract" | Types and JSON, required and optional functions, who gives which value, refusals are values and errors are defects |
| `kit` "Make a kit" | Services, layers, `imports.c`, `Fake` layers. moonrepo's four parts, with links to `proto` and `moon`. For an author in another repository, the permission for `extism_pdk` stays visible |
| `rental` "Write a rental plug-in" | Kayaks, from an empty file: write, test without Wasm, build, `market-check`, one line in `market.json`. The host is the same file |
| `shared` "Share one plug-in" | `market.json`, load, the closure for `hold`, the item name with the id of the rental, and why the plug-ins are separate values |

- [ ] **Step 1: Write a test in `site/pages_tests.blood`** that the section has these pages in this order. Run it. Expected: it fails.
- [ ] **Step 2: Write the pages.**
- [ ] **Step 3: Run** `(cd site && blood check && blood lint && blood test) && scripts/site.sh --out "$(mktemp -d)" --base /extism-blood-sdk`. Expected: pass, and no dead link.
- [ ] **Step 4: Look at each page in a browser**, wide and narrow, light and dark: no table or code block goes over the edge.
- [ ] **Step 5: Commit** `docs: explain how to build an application of plug-ins`.

### Task 12: The guides, part 2

**Files:** Create `docs/{choices,failures,trust,versions,components}.md`. Modify `site/pages.blood`, `docs/examples.md`, `docs/host-functions.md`, `docs/tasks.md`, `README.md`, `CHANGELOG.md` (section `Unreleased`).

| Page | It must say |
|---|---|
| `choices` "Select one of many" | One contract, many payment plug-ins. One module and four cards. A new way to pay |
| `failures` "When a plug-in fails" | The time limit of the caller includes the called plug-in. Keys. Undo in the opposite order. What `Stuck` means. State ends with the program, and what a real payment plug-in does with the key |
| `trust` "Trust" | A table: what each plug-in sees and can import. The host adds the seller and the key, and checks the price. The card number never goes to a rental. Limits. It is not a safe way to handle real cards |
| `versions` "Change the contract" | What keeps the number and what needs a new one, optional functions with `Plugin.has`, `market-check`, moonrepo's minimum version |
| `components` "Extism and the Component Model" | A table for types, composition, capabilities, resources, asynchronous calls, languages and tools. What the reader must do with Extism. When to use which. When the host must do each step itself, with approach 3 of the spec as a sketch |

- [ ] **Step 1: Read the current documentation** of the Component Model (component-model.bytecodealliance.org, and the WIT and Canonical ABI pages of WebAssembly/component-model) for each statement on `components`. Put the date and the links on the page. Leave out what the documentation does not support.
- [ ] **Step 2: Extend the test of the section** with these pages. Run it. Expected: it fails.
- [ ] **Step 3: Write the pages and the links.** `docs/examples.md` gets `hello` and `market`.
- [ ] **Step 4: Run** the site checks of Task 11, and look at each page.
- [ ] **Step 5: Commit** `docs: explain failures, trust and versions of an application`.

### Task 13: The complete check

- [ ] **Step 1: Run at the same time:** `blood test`, `blood test --asan`, `blood test --tsan`; then `scripts/acceptance.sh`, `scripts/readme_test.sh`, `scripts/market.sh`, the site checks, `shellcheck scripts/*.sh`. Expected: all pass.
- [ ] **Step 2: Compare each section of the spec with the result.** Correct the spec where the work showed a better way.
- [ ] **Step 3: Review of the complete branch** by a fresh reviewer, with the Review Focus of this plan. Fix Critical and Important findings with a test first.
- [ ] **Step 4: Push**, and check CI on both systems. Then ask Damian for the pull request.
