(module
  (import "extism:host/env" "input_offset" (func $in (result i64)))
  (import "extism:host/env" "input_length" (func $len (result i64)))
  (import "extism:host/env" "output_set" (func $out (param i64 i64)))
  (import "extism:host/env" "alloc" (func $alloc (param i64) (result i64)))
  (import "extism:host/env" "store_u8" (func $store (param i64 i32)))
  (global $stage (mut i32) (i32.const 0))
  ;; Simulates a GHC Wasm reactor: _initialize must run first (stage 0 -> 1),
  ;; then hs_init(0, 0) must run once (stage 1 -> 2).
  (func (export "_initialize")
    (if (i32.ne (global.get $stage) (i32.const 0)) (then unreachable))
    (global.set $stage (i32.const 1)))
  (func (export "hs_init") (param i32 i32)
    (if (i32.or (local.get 0) (local.get 1)) (then unreachable))
    (if (i32.ne (global.get $stage) (i32.const 1)) (then unreachable))
    (global.set $stage (i32.const 2)))
  (func (export "ready") (result i32) (local $b i64)
    (if (i32.ne (global.get $stage) (i32.const 2)) (then unreachable))
    (local.set $b (call $alloc (i64.const 5)))
    (call $store (local.get $b) (i32.const 114)) ;; r
    (call $store (i64.add (local.get $b) (i64.const 1)) (i32.const 101)) ;; e
    (call $store (i64.add (local.get $b) (i64.const 2)) (i32.const 97))  ;; a
    (call $store (i64.add (local.get $b) (i64.const 3)) (i32.const 100)) ;; d
    (call $store (i64.add (local.get $b) (i64.const 4)) (i32.const 121)) ;; y
    (call $out (local.get $b) (i64.const 5))
    (i32.const 0)))
