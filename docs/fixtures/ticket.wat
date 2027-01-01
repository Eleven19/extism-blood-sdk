(module
  (import "extism:host/user" "stamp" (func $stamp (param i64) (result i64)))
  (import "extism:host/env" "input_offset" (func $input (result i64)))
  (func (export "check") (result i32)
    (drop (call $stamp (call $input)))
    (i32.const 0)))
