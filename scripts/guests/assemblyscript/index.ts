import { Config, Host, Memory, Var } from "@extism/as-pdk";
import { error_set } from "@extism/as-pdk/lib/env";

export function myAbort(
  _message: string | null,
  _fileName: string | null,
  _lineNumber: u32,
  _columnNumber: u32
): void {}

export function count_vowels(): i32 {
  const cfg = Config.get("vowels");
  const vowels = cfg != null && cfg.length > 0 ? cfg : "aeiouAEIOU";
  const input = Host.inputString();
  let count: i32 = 0;
  for (let i = 0; i < input.length; i++) {
    if (vowels.indexOf(input.charAt(i)) >= 0) {
      count += 1;
    }
  }
  const prevBytes = Var.get("total");
  let prev: i32 = 0;
  if (prevBytes != null && prevBytes.length > 0) {
    prev = I32.parseInt(String.UTF8.decode(prevBytes.buffer));
  }
  const total = prev + count;
  Var.set("total", Uint8Array.wrap(String.UTF8.encode(total.toString())));
  Host.outputString(
    '{"count":' + count.toString() + ',"total":' + total.toString() + ',"vowels":"' + vowels + '"}'
  );
  return 0;
}

export function fail_empty(): i32 {
  const input = Host.inputString();
  if (input.length == 0) {
    const err = Memory.allocateString("input is empty");
    error_set(err.offset);
    return 1;
  }
  Host.outputString(input);
  return 0;
}
