# extism-blood-sdk 0.1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Blood program can load an Extism plug-in, call it, and give it config, variables, logs, host functions and HTTP.

**Architecture:** A C shim runs each plug-in on a worker thread over Wasmtime's C API and gives each host call to Blood as an event. The package `extism` (`core/`) is a loop over these events. The package `extism.http` (`http/`) connects Blood's HTTP client.

**Tech Stack:** Blood 0.0.28, C11 with pthreads, Wasmtime C API 48.0.12, Extism kernel v1.42.0.

**Spec:** [`docs/superpowers/specs/2026-12-31-extism-blood-sdk-design.md`](../specs/2026-12-31-extism-blood-sdk-design.md)

## Global Constraints

- `toolchain: "0.0.28"` in `workspace.blood`. LLVM 22 for `BLOOD_CC` and `BLOOD_WASM_LD`.
- `core` has `caps: []`. Its C symbols start with `extism_blood_`.
- Official Wasmtime files, `https://github.com/bytecodealliance/wasmtime/releases/download/v48.0.12/wasmtime-v48.0.12-<platform>-c-api.tar.xz`:
  - `aarch64-macos`: `68d78134443917d4b57c32c5c899f48a78d0c0916c82f12e448ee52ada45876d`
  - `x86_64-linux`: `90dc896b79480ac4725cad43cb2a3b9173eaf7501e3bdae919dc1c285723455c`
- Kernel: `runtime/src/extism-runtime.wasm` of extism/extism `v1.42.0`, SHA-256 `d1389b31abecf23eec65b4430d86f99f736aeb05c40948dbbe2f88cb17815803`. Do not change it.
- PDK examples: Eleven19/extism-blood-pdk at `d833f53b280913634671d62ba78c04ab40dc6ed1`. Do not change that repository.
- Text in Simplified Technical English. The spelling is `extism`.
- Commits: author and committer `Damian Reeves <957246+DamianReeves@users.noreply.github.com>`. No AI attribution.
- Work on the branch `feat/sdk-0.1`. Damian approved commits and pushes of this branch. A release, tag, pull request, merge or GitHub Pages needs a new approval.
- `blood check`, `blood lint` and `blood test` pass at the end of each task.

## Review Focus

- A URL that hides its host, such as `https://allowed.test@evil.test/` or `https://EVIL.test/`: the check uses the real host. (Task 7)
- A host function that takes longer than the time limit: the plug-in stops with `Timeout` when the function returns. (Task 5)
- Empty input, empty output and 10 MB of input: the same bytes come back. (Task 2)
- 200 plug-ins opened and closed one after the other: no thread stays. (Task 2)
- A variable that is replaced many times: only its last size counts. (Task 3)

## Files

| File | Contents |
|---|---|
| `workspace.blood` | Members, toolchain, grants for `http` |
| `scripts/repack_wasmtime.sh` | Makes the archives |
| `scripts/kernel.sh` | Checks the kernel and writes `core/kernel.h` |
| `core/shim.c`, `core/kernel.h` | Worker thread, Wasmtime, kernel |
| `core/wasmtime.blood` | `extern service Wasmtime`, only used in `core` |
| `core/manifest.blood` | `Manifest`, `Memory`, JSON, hash |
| `core/errors.blood` | `LoadError`, `CallError` |
| `core/values.blood` | `ValType`, `HostFn`, `Value`, `HostCall`, `Reply` |
| `core/env.blood` | Answers for config, variables, logs and HTTP |
| `core/http.blood` | `Http`, `Http.Denied`, host patterns |
| `core/plugin.blood` | `Plugin` and its calls, bundle `Live` |
| `core/*_tests.blood` | Tests next to each file. `core/fixtures_tests.blood` has the modules |
| `http/live.blood`, `http/live_tests.blood` | The HTTP layers |
| `examples/{greet,loud,relay}` | Programs for the acceptance test |
| `scripts/acceptance.sh`, `scripts/reference.c` | Comparison with `libextism` and the CLI |
| `docs/*.md`, `docs/snippets/` | Guides, and their code |
| `site/`, `scripts/site.sh` | The documentation site |
| `.github/workflows/ci.yml` | CI |

## Test modules

`core/fixtures_tests.blood` has these two constants. They ran correctly on Wasmtime 48.0.12.

```blood
namespace extism

pub const EDGE: str = r#"(module
  (import "extism:host/env" "input_offset" (func $in (result i64)))
  (import "extism:host/env" "input_length" (func $len (result i64)))
  (import "extism:host/env" "output_set" (func $out (param i64 i64)))
  (import "extism:host/env" "error_set" (func $err (param i64)))
  (memory (export "memory") 1)
  (global $n (mut i32) (i32.const 0))
  (func (export "echo") (result i32) (call $out (call $in) (call $len)) (i32.const 0))
  (func (export "quiet") (call $out (call $in) (call $len)))
  (func (export "code7") (result i32) (i32.const 7))
  (func (export "says") (result i32) (call $err (call $in)) (i32.const 1))
  (func (export "spin") (result i32) (loop $l (br $l)) (i32.const 0))
  (func (export "deep") (result i32) (call $deep))
  (func $deep (result i32) (i32.add (call $deep) (i32.const 1)))
  (func (export "dirty") (result i32) (global.set $n (i32.const 5)) (unreachable))
  (func (export "count") (result i32) (global.set $n (i32.add (global.get $n) (i32.const 1))) (global.get $n))
  (func (export "takes") (param i32) (result i32) (i32.const 0))
  (func (export "grow") (result i32) (if (result i32) (i32.eq (memory.grow (i32.const 100)) (i32.const -1)) (then (i32.const 9)) (else (i32.const 0)))))"#

pub const SHOUT: str = r#"(module
  (import "extism:host/user" "shout" (func $shout (param i64) (result i64)))
  (import "extism:host/env" "input_offset" (func $in (result i64)))
  (import "extism:host/env" "length" (func $length (param i64) (result i64)))
  (import "extism:host/env" "output_set" (func $out (param i64 i64)))
  (func (export "run") (result i32) (local $r i64)
    (local.set $r (call $shout (call $in)))
    (call $out (local.get $r) (call $length (local.get $r))) (i32.const 0)))"#
```

Tasks 3 and 7 test config, variables, logs and HTTP with a third module, `ENV`. The implementer writes it. Its exports:

| Export | Action |
|---|---|
| `config` | Input is a key. Output is the block of `config_get` |
| `get` | Input is a key. Output is the block of `var_get` |
| `set` | Input is one key byte, then the value. Calls `var_set(key, value)`. With no value, the second argument is 0 |
| `log` | Calls `log_warn` with the input |
| `level` | Returns `get_log_level()` as its code |
| `send` | Input is the request JSON. Calls `http_request(input, 0)`. Output is the body |
| `status`, `headers` | Calls `http_request` as `send`, then gives `http_status_code()` as its code, or `http_headers()` as output |

---

### Task 1: Wasmtime archives

**Files:** Create `scripts/repack_wasmtime.sh`.

**Interfaces:**
- Produces: `dist/wasmtime-48.0.12-1-macos-arm64.tar.gz`, `dist/wasmtime-48.0.12-1-linux-x64.tar.gz` and `dist/SHA256SUMS`. Each archive has `include/`, `lib/libwasmtime.a` and `LICENSE` at its root. Task 2 uses the URLs `https://github.com/Eleven19/extism-blood-sdk/releases/download/wasmtime-48.0.12-1/<file>`.

- [ ] **Step 1: Write the script.** `repack_wasmtime.sh [OUT_DIR]` downloads both files, checks the two SHA-256 values of the Global Constraints, and stops if one is wrong. To give the same bytes each time and on each system, it writes the archive with `python3` (`tarfile` in USTAR format: sorted names, owner 0, mode 0644 or 0755, time 0; `gzip` with time 0 and level 9). Add `dist/` to `.gitignore`.
- [ ] **Step 2: Run it two times.** Run: `scripts/repack_wasmtime.sh dist && scripts/repack_wasmtime.sh dist2 && diff dist/SHA256SUMS dist2/SHA256SUMS; rm -r dist2`. Expected: no difference.
- [ ] **Step 3: Check that a wrong checksum stops it.** Change one digit in a copy of the script. Expected: exit code 1, and no file in `dist`.
- [ ] **Step 4: Commit** `build: repack the Wasmtime C API`.
- [ ] **Step 5: STOP. Ask Damian for approval to publish.** Show the two files, their sizes and SHA-256 values. After approval: create the release `wasmtime-48.0.12-1` as a pre-release that is not "latest", download both files again, and compare the SHA-256 values.

### Task 2: Load a plug-in and call it

**Files:** Create `workspace.blood`, `core/package.blood`, `scripts/kernel.sh`, `core/kernel.h`, `core/shim.c`, `core/wasmtime.blood`, `core/errors.blood`, `core/manifest.blood`, `core/values.blood`, `core/http.blood`, `core/plugin.blood`, `core/fixtures_tests.blood`, `core/plugin_tests.blood`, `THIRD-PARTY-NOTICES.md`, `.github/workflows/ci.yml`.

**Interfaces:**
- Consumes: the archive URLs of Task 1.
- Produces:

```blood
pub struct Manifest { ... }                                   // fields grow in Tasks 3 to 7
pub fn Manifest.new(move wasm: Vec<u8>) -> Manifest
pub fn Manifest.file(path: str) -> Manifest needs { std.sys.Fs } fails { std.sys.IoError }

pub linear struct Plugin { ... }
pub fn Plugin.open(move manifest: Manifest, move functions: Vec<HostFn>) -> Plugin needs { Wasmtime } fails { LoadError }
pub fn Plugin.close(move p: Plugin) needs { Wasmtime }
pub fn Plugin.has(p: Plugin, name: str) -> bool needs { Wasmtime }
pub fn Plugin.call(mut p: Plugin, name: str, input: [u8]) -> Vec<u8> needs { Wasmtime, Http, std.Log } fails { CallError }
pub fn Plugin.call_text(mut p: Plugin, name: str, input: str) -> str ...            // same needs and fails as call
pub fn Plugin.call_json<I: std.Json, O: std.Json>(mut p: Plugin, name: str, input: I) -> O ...
```

  `LoadError` and `CallError` have all variants of the spec from this task on. `Http` and `Http.Denied` are as in Task 7, and `HostFn` is as in Task 4: declare the types here, and use them there.
- Shim, called only through `Wasmtime` (each `priv fn`, on a `Raw` handle):

```blood
fn new(max_pages: i64) -> Option<Raw>                                       // -1: no limit
fn define(p: Raw, module: [u8], name: [u8], params: [u8], result: u8) -> bool
fn load(p: Raw, wasm: [u8]) -> bool                                         // false: read text 1
fn has(p: Raw, name: [u8]) -> bool
fn start(p: Raw, name: [u8], input: [u8], timeout_ms: u64) -> i32           // 0: no limit
fn answer(p: Raw, data: [u8]) -> i32                                        // a block or no result
fn answer_number(p: Raw, bits: u64) -> i32
fn text(p: Raw, which: u32, mut out: [u8]) -> u64                           // 0 output, 1 error, 2 function, 3 module
fn arg(p: Raw, i: u64, mut out: [u8]) -> u64                                // bytes of a block
fn arg_number(p: Raw, i: u64) -> u64
fn code(p: Raw) -> i32
fn trap(p: Raw) -> i32                                                      // Wasmtime's code, or -1
fn remaining_ms(p: Raw) -> u64
fn abort(p: Raw)
fn close(p: Raw)
```

  `start` and `answer` return the next event: 0 done, 1 host call, 2 trap, 3 timeout, 4 no function, 5 bad signature.
  Letters for `params` and `result`: `B` block that the shim frees, `b` block that it does not free, `i` `I` `f` `d` numbers, 0 none.

- [ ] **Step 1: Write the tests** in `core/plugin_tests.blood`. Each one opens `EDGE` with `extism.Live` and `std.Log.Null`.

```blood
test "gives input and output" {
    assert p.call_text("echo", "hi")? == "hi"
    assert p.call_text("quiet", "hi")? == "hi"          // no result: code 0
    assert p.call("echo", [])?.len() == 0
    let big = Vec.filled<u8>(10_000_000, 7)
    assert p.call("echo", big)? == big
}
test "gives the failures of a plug-in" {
    // code7   -> CallError.Plugin { message: "the plug-in returned the code 7", code: 7 }
    // says    -> CallError.Plugin { message: "hi", code: 1 } for the input "hi"
    // missing -> CallError.NoFunction { name: "missing" }
    // takes   -> CallError.BadSignature { name: "takes" }
}
test "refuses a module that is not valid" { /* "nope" -> LoadError.Invalid */ }
test "refuses an import that is not known" { /* SHOUT, no functions -> LoadError.Invalid, message contains "shout" */ }
test "knows its functions" { assert p.has("echo") && !p.has("missing") }
test "refuses output that is not text" { /* call_text("echo") path with bytes ff fe -> CallError.BadOutput */ }
test "opens and closes 200 plug-ins" { }
```

- [ ] **Step 2: Run them.** Run: `blood test`. Expected: refused, because `extism.Plugin` does not exist.
- [ ] **Step 3: Write `scripts/kernel.sh`.** It downloads the kernel, checks the SHA-256, and writes `core/kernel.h` with the comment "Copyright Dylibso, BSD-3-Clause, see THIRD-PARTY-NOTICES.md". With `--check` it only compares. Add both license texts to `THIRD-PARTY-NOTICES.md`.
- [ ] **Step 4: Write the packages.** `core/package.blood` has `name: "extism"`, `src: "."`, `caps: []`, the two `Archive`s, `c_sources: ["shim.c"]`, `libs: ["wasmtime"]`, `c_flags: ["-std=gnu11", "-O2", "-Wall", "-Wextra"]`, the macOS frameworks `Security`, `CoreFoundation`, `SystemConfiguration`, and for Linux `libs: ["dl", "m"]`, `ld_flags: ["-pthread"]`.
- [ ] **Step 5: Write `core/shim.c`.** Rules that the signatures do not show:
  - Engine: epoch interruption on, `max_wasm_stack` 8 MiB, `async_stack_size` 9 MiB. Worker stack 16 MiB.
  - The engine and the compiled modules live as long as the plug-in. The store, the linker and the instances are made again after `abort`, event 2 or event 3, and after a call of `_start`.
  - Before each call: `error_set(0)`, `reset`, `alloc` and `input_set`. After a new instance: call `__wasm_call_ctors` or, without it, `_initialize`, one time.
  - `new` defines all functions of `extism:host/env` that the kernel does not have: `config_get`, `var_get`, `var_set`, `http_request`, `http_status_code`, `http_headers`, `log_trace`, `log_debug`, `log_info`, `log_warn`, `log_error`, `get_log_level`. Until Tasks 3 and 7 answer them, a call of one is an `abort`.
  - Offset 0 is not a block. Its length is 0, and an empty answer is offset 0. Check each offset and length from the plug-in against the size of the memory before a copy.
  - `load` compares the imports of the module with the defined functions, and names the first one that is missing.
  - Every allocation is checked. A failure gives event 2 with the text "out of memory", not a crash.
- [ ] **Step 6: Write the Blood files**, with `errdefer Wasmtime.abort(raw)` in the event loop. `pub bundle Live = { Wasmtime, Http.Denied }`. Run: `blood test`. Expected: all pass.
- [ ] **Step 7: Run with sanitizers.** Run: `blood test --asan` and `blood test --tsan`. Expected: pass. If a report comes only from Wasmtime's own code, write down its text and why it is not ours.
- [ ] **Step 8: Write CI** as in the PDK: the same pinned actions, runners, LLVM and Blood installer, with `blood check`, `blood lint`, `blood test` and `scripts/kernel.sh --check`. Commit `feat: load plug-ins and call them`.
- [ ] **Step 9: Push the branch** and look at CI. Linux must pass before Task 3, because no probe ran there.

### Task 3: Config, variables and logs

**Files:** Create `core/env.blood`, `core/env_tests.blood`. Modify `core/manifest.blood`, `core/plugin.blood`, `core/fixtures_tests.blood`.

**Interfaces:**
- Produces: `Manifest.with_config(move m, key: str, value: str) -> Manifest`, `Manifest.with_max_var_bytes(move m, bytes: u64) -> Manifest`.

- [ ] **Step 1: Write the tests.**

```blood
test "gives config" { /* key "a" -> "1"; key "b" -> ""; key with an empty value -> "" */ }
test "keeps variables between calls" { /* set "kone", get "k" -> "one"; set "k" with no value, get "k" -> "" */ }
test "limits variables" {
    // max_var_bytes 100: set "k" + 40 bytes -> ok (1 + 40 + 48 = 89), set it again 10 times -> ok,
    // set "j" + 40 bytes -> CallError.VarsFull { max_bytes: 100 }; get "k" still gives its 40 bytes
}
test "a limit of 0 disables variables" { /* set -> VarsFull { max_bytes: 0 } */ }
test "gives logs to std.Log" { /* a recording layer gets (.Warn, "extism", "hi") */ }
test "gives the log level" { /* layer enabled from Warn -> code 3; std.Log.Null -> code 2147483647 */ }
```

- [ ] **Step 2: Run them.** Expected: fail.
- [ ] **Step 3: Implement.** Levels: Trace 0, Debug 1, Info 2, Warn 3, Error 4, none 2147483647. Default limit 1048576 bytes. The shim frees the key, value and log blocks.
- [ ] **Step 4: Run `blood test`.** Expected: pass. Commit `feat: config, variables and logs`.

### Task 4: Host functions

**Files:** Create `core/host_tests.blood`. Modify `core/values.blood`, `core/plugin.blood`.

**Interfaces:**
- Produces:

```blood
pub enum ValType { Block, I32, I64, F32, F64 }
pub struct HostFn { pub name: str, pub params: Vec<ValType> = [.Block], pub result: Option<ValType> = .Some(.Block), pub module: str = "extism:host/user" }
pub fn HostFn.block(name: str) -> HostFn
pub enum Value { Block { data: Vec<u8> }, I32 { v: i32 }, I64 { v: i64 }, F32 { v: f32 }, F64 { v: f64 }, None }
pub trait Reply { fn value(move x: Self) -> Value }   // str, Vec<u8>, i32, i64, f32, f64, (), Value
pub struct HostCall { pub module: str, pub name: str, pub args: Vec<Value> }
pub fn HostCall.text(c: HostCall) -> str fails { CallError }     // first argument
pub fn HostCall.bytes(c: HostCall) -> Vec<u8> fails { CallError }
pub fn Plugin.call_with<R: Reply + std.Storable>(mut p: Plugin, name: str, input: [u8], host: (HostCall) -> R fails E) -> Vec<u8>
    needs { Wasmtime, Http, std.Log } fails { CallError, E }
```

- [ ] **Step 1: Write the tests.**

```blood
test "answers with a closure" { /* SHOUT, service Voice, captured counter: "hi" -> "HI", counter == 1 */ }
test "a failure of the closure comes back with its type" { /* catch Mine.No; the next call works */ }
test "a wrong type of answer fails" { /* closure returns 5 as i64 -> CallError.BadReply { name: "shout" } */ }
test "call has no host functions" { /* p.call("run") on SHOUT -> CallError.BadReply { name: "shout" } */ }
test "gives and gets numbers" { /* WAT with (param i32 i64 f32 f64) (result f64): each value is exact, also -1 and 0.5 */ }
test "two functions of the same name in two modules" { /* HostCall.module tells which one */ }
```

- [ ] **Step 2: Run them.** Expected: fail.
- [ ] **Step 3: Implement.** `call` is `call_with` and a closure that fails with `BadReply`. An empty block is a correct answer for `Block`. `Plugin.open` refuses the same module and name two times, and any name in `extism:host/env`, with `LoadError.Invalid`.
- [ ] **Step 4: Run `blood test`.** Expected: pass. Commit `feat: host functions as closures`.

### Task 5: Time limit, memory limit and new instances

**Files:** Create `core/limits_tests.blood`. Modify `core/shim.c`, `core/manifest.blood`, `core/plugin.blood`.

**Interfaces:**
- Produces: `Manifest.with_timeout_ms(move m, ms: u64) -> Manifest`, `Manifest.with_max_pages(move m, pages: u32) -> Manifest`.

- [ ] **Step 1: Write the tests.**

```blood
test "stops a loop" { /* 200 ms: spin -> CallError.Timeout { after_ms: 200 }, in less than 2 s; then echo works */ }
test "includes the time of a host function" { /* SHOUT, 50 ms, closure sleeps 200 ms -> Timeout { after_ms: 50 } */ }
test "a full stack is a trap" { /* deep -> CallError.Trap { trap: 0, .. }; then echo works */ }
test "a trap gives a new instance" { /* dirty -> Trap { trap: 9, .. }; count -> code 1. The old instance would give 6 */ }
test "a failure keeps the instance" { /* count -> code 1, count -> code 2 */ }
test "variables stay after a trap" { }
test "limits the memory" { /* max_pages 50: grow -> code 9; no limit: grow -> ok */ }
test "two plug-ins in two tasks" { /* spin with 200 ms in one, echo in the other: echo works */ }
```

- [ ] **Step 2: Run them.** Expected: fail.
- [ ] **Step 3: Implement.** The time is absolute from `start`, with a monotonic clock: `pthread_condattr_setclock` on Linux, `pthread_cond_timedwait_relative_np` on macOS. At the limit, set the cancel flag of the plug-in and increment the epoch. `answer` after the limit cancels at once. The memory limit is `wasmtime_store_limiter(store, pages * 65536, -1, -1, -1, -1)`.
- [ ] **Step 4: Run `blood test`, `blood test --asan` and `blood test --tsan`.** Expected: pass. Commit `feat: limits and recovery after a trap`.

### Task 6: Manifest in JSON

**Files:** Create `core/manifest_tests.blood`. Modify `core/manifest.blood`.

**Interfaces:**
- Produces: `Manifest.from_json(json: str) -> Manifest needs { std.sys.Fs } fails { LoadError, std.sys.IoError }`, `Manifest.with_hash(move m, sha256: str) -> Manifest`.

- [ ] **Step 1: Write the tests** (with `std.sys.MemFs`).

```blood
test "reads all fields" { /* path, name, hash, config, timeout_ms, allowed_hosts, memory: each value is in the Manifest */ }
test "reads data in base64" { }
test "refuses what is not known" { /* {"wsm":[]} -> LoadError.BadManifest */ }
test "refuses what 0.1 does not have" { /* url, two modules, allowed_paths {"a":"b"} -> LoadError.Unsupported; allowed_paths {} is ok */ }
test "refuses no module, or path and data together" { /* BadManifest */ }
test "checks the hash" { /* wrong -> LoadError.BadHash { expected, actual }; capital letters are ok */ }
```

- [ ] **Step 2: Run them.** Expected: fail.
- [ ] **Step 3: Implement** with `@std.Json(deny_unknown_fields)`, `std.enc.base64_decode_vec` and `std.crypto.sha256`. Paths are relative to the current folder, as in the Rust SDK. `Plugin.open` checks the hash.
- [ ] **Step 4: Run `blood test`.** Expected: pass. Commit `feat: read an Extism manifest`.

### Task 7: The HTTP service and allowed hosts

**Files:** Create `core/http_tests.blood`. Modify `core/http.blood`, `core/env.blood`, `core/manifest.blood`.

**Interfaces:**
- Produces:

```blood
pub struct HttpRequest { pub url: str, pub method: str, pub headers: Vec<(str, str)>, pub body: Vec<u8>, pub timeout_ms: Option<u64>, pub max_response_bytes: u64 }
pub struct HttpResponse { pub status: u16, pub headers: Vec<(str, str)> = [], pub body: Vec<u8> = [] }
pub enum HttpError { NoClient, BadRequest { message: str }, Failed { message: str }, Timeout, TooLarge { max_bytes: u64 } }
pub shareable service Http { fn send(request: HttpRequest) -> HttpResponse fails { HttpError }; }
pub layer Http.Denied: Http                              // always HttpError.NoClient
pub fn host_allowed(patterns: [str], host: str) -> bool
// Manifest.with_allowed_host(move m, pattern: str), with_max_http_response_bytes(move m, bytes: u64), with_response_headers(move m)
```

- [ ] **Step 1: Write the tests** with a recording layer of `Http`.

```blood
test "compares hosts" {
    assert host_allowed(["*.a.test"], "x.a.test") && !host_allowed(["*.a.test"], "a.test")
    assert host_allowed(["a?.test"], "ab.test") && host_allowed(["*"], "a.test")
    assert !host_allowed([], "a.test") && !host_allowed(["a.test"], "a.test.evil.test")
}
test "uses the real host" {
    // allowed "allowed.test": "https://allowed.test@evil.test/", "https://evil.test/#allowed.test",
    // "https://evil.test\\@allowed.test/" -> HttpNotAllowed, and the layer gets no request
    // "https://ALLOWED.test/x" -> the layer gets "https://allowed.test/x"
}
test "gives the answer" { /* body, status 404 as a code, headers only after with_response_headers, names in small letters */ }
test "uses the defaults" { /* no method -> "GET"; max_response_bytes 52428800; timeout_ms is not more than the time that remains */ }
test "a failure stops the plug-in" { /* Http.Denied -> CallError.Http { error: HttpError.NoClient } */ }
test "a timeout of the client is a Timeout" { /* HttpError.Timeout after the limit -> CallError.Timeout */ }
```

- [ ] **Step 2: Run them.** Expected: fail.
- [ ] **Step 3: Implement.** Parse with `std.url.parse`, compare `Url.host`, and send `Url.text`. Accept only `http` and `https`. Refuse a URL with user information with `BadRequest` after the host check. The method becomes capital letters. A new request clears the status and headers of the old one. The core also checks the size of the answer.
- [ ] **Step 4: Run `blood test`.** Expected: pass. Commit `feat: HTTP service with allowed hosts`.

### Task 8: The package `extism.http`

**Files:** Create `http/package.blood`, `http/live.blood`, `http/live_tests.blood`. Modify `workspace.blood`.

**Interfaces:**
- Consumes: `extism.Http`, `HttpRequest`, `HttpResponse`, `HttpError` of Task 7.
- Produces: layers `FromClient`, `Public` and `Any`; `bundle Live = { extism.Wasmtime, http.DnsLookup, tls.Unaudited, Public }`; `bundle Unrestricted = { extism.Wasmtime, http.DnsLookup, tls.Unaudited, Any }`.

- [ ] **Step 1: Write the packages.** `http/package.blood` has the six capabilities and the dependencies `extism` (`caps: []`, `allow_ffi: true`), `http` (the six capabilities) and `tls` (`caps: [.Fs]`), the last two with `source: .Blood`. The workspace gets the grants `["http", "schedule"]` with `.Clock` and `["http", "tls.io"]` with `.Fs .Net`. There is no grant for `tls`, because it is a direct dependency. Run `blood pkg lock`.
- [ ] **Step 2: Write the tests** with `http.Client.Stub`.

```blood
test "sends method, headers and body" { }
test "gives status, headers and body" { /* 404 is an answer, 302 is an answer and is not followed */ }
test "gives the failures" { /* timeout -> HttpError.Timeout; body over the limit -> TooLarge; other -> Failed with the URL */ }
test "refuses a method that is not known" { /* "BREW" -> HttpError.BadRequest */ }
```

- [ ] **Step 3: Run them.** Expected: fail.
- [ ] **Step 4: Implement.** `Public` and `Any` make `http.ClientFetch` for each request: `Public` with `ClientFetchConfig.default()`, `Any` with `allow_http: true, allow_private_ips: true`. `timeout_ms` becomes `total_ms`. Without it, use the defaults of Blood's client. The documentation of `Live` says: "Blood's TLS is not audited. To use this bundle is to accept that."
- [ ] **Step 5: Run `blood test`.** Expected: pass. Commit `feat: HTTP on Blood's client`.

### Task 9: Examples and comparison with Extism

**Files:** Create `examples/{greet,loud,relay}/` (one program each), `scripts/acceptance.sh`, `scripts/reference.c`. Modify `workspace.blood`, `.github/workflows/ci.yml`.

**Interfaces:**
- Consumes: the full API.
- Produces: programs that print `ok OUTPUT` or `error MESSAGE` for each of two calls, as `scripts/host.c` of the PDK does.

- [ ] **Step 1: Write the examples.** `greet MODULE INPUT [KEY=VALUE]`, `loud MODULE INPUT` (closure with a service), `relay MODULE INPUT URL` (`extism.http.Unrestricted`, allowed host `127.0.0.1`).
- [ ] **Step 2: Write `scripts/acceptance.sh`.** It gets the PDK at the commit of the Global Constraints, builds its four plug-ins, and runs these cases in this SDK and in `reference.c` on `libextism` 1.42.0. Then it compares the lines:
  - `greet` with and without config, and with input `{}`; `count` two times; `loud`; `relay` with 200, 404 and a host that is not allowed. The CLI 1.6.2 is a second reference for the same cases.
  - `EDGE`: `echo`, `quiet`, `code7`, `says`, `spin` with a limit, `deep`. Compare the kind of result. Messages of traps are different.
  - Intended difference: `dirty`, then `count`. This SDK gives 1, `libextism` gives 6.
  - A local TLS 1.3 server with a self-signed certificate: `relay` fails with `BadCert`.
- [ ] **Step 3: Run it.** Run: `scripts/acceptance.sh`. Expected: `ok` for each case, exit 0. Without `LIBEXTISM` it skips that part, but not in CI.
- [ ] **Step 4: Add it to CI**, with the pinned `libextism` and CLI downloads of the PDK workflow. Commit `test: compare with Extism`.

### Task 10: Guides and the documentation site

**Files:** Create `docs/*.md` (one guide for each slug below), `docs/snippets/` (package `snippets`), `site/` (its own project, not a member of the workspace), `scripts/site.sh`. Modify `workspace.blood`, `.gitignore`, `.github/workflows/ci.yml`.

**Interfaces:**
- Consumes: the structure of `site/` in the PDK at the commit of the Global Constraints: `sections()`, `site_files(root, base)`, `check_links(files, base)`, `include_code`, `reference(root)`, `App.Files`.
- Produces: `scripts/site.sh` serves `http://localhost:8080`. `scripts/site.sh --out DIR --base /extism-blood-sdk` writes static files.

Slugs, in reading order:
- Start here: `start`, `blood`, `install`, `test`.
- Guides: `calls`, `manifest`, `host-functions`, `logging`, `http`, `limits`, `tasks`.
- Look it up: `reference`, `examples`, `how-it-works`, `differences` (from the Rust SDK), `troubleshooting`, `changelog`.

- [ ] **Step 1: Copy the site program of the PDK** (`app`, `items`, `layout`, `main`, `markup`, `pages`, `reference`, and their tests, fonts with `OFL.txt`, `style.css`). Remove the parts that run plug-ins in the browser: `demo.blood`, `demo.js`, `host.js`, `plugins`. This SDK is a native host, so a browser cannot run it.
- [ ] **Step 2: Change the tests first.** `sections()` has the slugs above. `reference` has the public items of both packages, with the prefix `extism.` or `extism.http.`, and does not show `priv` items. `check_links` accepts the full site: a test makes `site_files("..", "/extism-blood-sdk")` and checks it. Run: `cd site && blood test`. Expected: fail.
- [ ] **Step 3: Write the guides.** Each code block longer than two lines comes from a file that `blood test` compiles: `docs/snippets/*.blood` or `examples/`. The site includes it with ` ```blood FILE#ITEM `. `http.md` has the opt-in, the exact `Grant` lines, and the statement on audits.
- [ ] **Step 4: Write the home page:** what the SDK is, one host program with its real output, how the plug-in and the host take turns, the links to all pages, and the state of the project.
- [ ] **Step 5: Run it.** Run: `cd site && blood check && blood lint && blood test`, then `scripts/site.sh --out DIR --base /extism-blood-sdk`. Expected: pass. Look at the home page, a guide and the reference in a browser, with a wide and a narrow window, light and dark.
- [ ] **Step 6: Add the site to CI** as in the PDK: checks and build on each run, deployment to GitHub Pages only from `main`. Commit `docs: add guides and a documentation site`.

### Task 11: README and release preparation

**Files:** Modify `README.md`. Create `CHANGELOG.md`.

- [ ] **Step 1: Write the README:** what it is, a link to the site, the install line (`blood pkg add github:Eleven19/extism-blood-sdk@v0.1.0 --path core --name extism --allow-ffi`), one full example, the HTTP opt-in, limits of 0.1, licenses. Details stay in the guides.
- [ ] **Step 2: Test it as a user.** In an empty folder, use only the commands and code of `README.md` and `docs/http.md`, with the commit of the branch in place of the tag. Expected: the program builds and prints the output that the text shows, one time without HTTP and one time with `extism.http.Live`.
- [ ] **Step 3: Commit** `docs: describe version 0.1`.
- [ ] **Step 4: STOP. Ask Damian** about the pull request, the merge, GitHub Pages for this repository, and the tag `v0.1.0`.
