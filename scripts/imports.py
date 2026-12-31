#!/usr/bin/env python3
"""Prints the functions that a Wasm module imports, one line for each: `imports.py FILE [MODULE]`.

With MODULE, it prints only the names of the functions from that module.
"""
import sys


def number(data, at):
    """Reads an unsigned LEB128 number, and returns it with the next position."""
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 0x7F) << shift
        shift += 7
        if byte < 0x80:
            return value, at


def text(data, at):
    size, at = number(data, at)
    return data[at : at + size].decode(), at + size


def functions(data):
    if data[:8] != b"\0asm\1\0\0\0":
        sys.exit("this is not a Wasm module")
    at = 8
    while at < len(data):
        section = data[at]
        size, at = number(data, at + 1)
        if section == 2:
            count, at = number(data, at)
            for _ in range(count):
                module, at = text(data, at)
                name, at = text(data, at)
                if data[at] != 0:
                    sys.exit(f"{module} {name} is not a function")
                _, at = number(data, at + 1)
                yield module, name
            return
        at += size


with open(sys.argv[1], "rb") as file:
    found = list(functions(file.read()))
if len(sys.argv) > 2:
    print(" ".join(sorted(name for module, name in found if module == sys.argv[2])))
else:
    for module, name in found:
        print(module, name)
