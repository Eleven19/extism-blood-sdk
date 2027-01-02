import json
import extism


@extism.plugin_fn
def count_vowels():
    vowels = extism.Config.get_str("vowels") or "aeiouAEIOU"
    text = extism.input_str()
    count = sum(1 for ch in text if ch in vowels)
    prev_raw = extism.Var.get_str("total")
    prev = int(prev_raw) if prev_raw else 0
    total = prev + count
    extism.Var.set("total", str(total))
    extism.output_str(json.dumps({"count": count, "total": total, "vowels": vowels}, separators=(",", ":")))


@extism.plugin_fn
def fail_empty():
    text = extism.input_str()
    if not text:
        raise Exception("input is empty")
    extism.output_str(text)
