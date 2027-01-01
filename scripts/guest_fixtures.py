"""Prepare the Rust and C plug-ins for the host comparisons."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess


FLAGS = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0


def download(path, url, digest):
    data = subprocess.check_output(
        ["curl", "-fsSL", "--retry", "3", "--retry-all-errors", url], creationflags=FLAGS
    )
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f"SHA-256 mismatch for {url}")
    path.write_bytes(data)


def prepare(work, rust_only):
    download(work / "count_vowels.wasm",
             "https://github.com/extism/plugins/releases/download/v1.1.1/count_vowels.wasm",
             "72dfe2c69d8e5ac50886b7961664af6cccbbdcabeb45ce48270db2242778ce25")
    if rust_only:
        return

    # The C PDK v1.1.0 is a single header. Use the same LLVM tools as Blood.
    download(work / "extism-pdk.h",
             "https://raw.githubusercontent.com/extism/c-pdk/805e1b086b51657d3b391078ec353498ddd55fa4/extism-pdk.h",
             "8500ecad7a5e1405a8206e4585e42b96e7be80f2113fe73a6299f1008fc44c4a")
    source = Path(__file__).resolve().with_name("c_guest.c")
    subprocess.run([os.environ.get("BLOOD_CC", "clang"), "--target=wasm32-unknown-unknown",
                    "-ffreestanding", "-O2", "-I", work, "-c", source, "-o", work / "guest.o"],
                   check=True, creationflags=FLAGS)
    subprocess.run([os.environ.get("BLOOD_WASM_LD", "wasm-ld"), "--no-entry",
                    work / "guest.o", "-o", work / "c_guest.wasm"], check=True, creationflags=FLAGS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--rust-only", action="store_true")
    args = parser.parse_args()
    prepare(args.directory, args.rust_only)
