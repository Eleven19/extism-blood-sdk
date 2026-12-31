"""Build both programs and check what each directory grant permits."""
from pathlib import Path
import os
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
FLAGS = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0


def check():
    with tempfile.TemporaryDirectory(prefix="wasi-example-") as tmp:
        work = Path(tmp)
        guest = ROOT / "dist" / "wasi_guest.wasm"
        host = ROOT / "dist" / ("wasi_host.exe" if os.name == "nt" else "wasi_host")
        dock = work / "boarding passes"
        dock.mkdir()
        name = dock / "name.txt"
        ticket = dock / "pass.txt"
        name.write_bytes(b"Ada\n")

        for target, path, options in [
            ("wasi_guest.main", guest, ["--target", "wasm32-wasip1"]),
            ("wasi_host.main", host, []),
        ]:
            subprocess.run(["blood", "build", target, *options, "-o", path],
                           cwd=ROOT, check=True, creationflags=FLAGS)

        def run(folder, stdout, stderr, saved):
            args = [host, guest]
            if folder is not None:
                args.append(folder)
            result = subprocess.run(args, cwd=dock, capture_output=True, check=True,
                                    encoding="utf-8", creationflags=FLAGS)
            actual = (result.stdout, result.stderr, ticket.read_bytes() if ticket.exists() else None)
            expected = (stdout, stderr, saved)
            if actual != expected:
                raise AssertionError(f"{folder!r} gave {actual!r}, expected {expected!r}")

        # Even the current folder needs an explicit grant.
        line = "Boarding pass for Ada\n"
        denied = "Could not create pass.txt\n"
        run(None, "", "Cannot read a name of 1 to 64 bytes from name.txt\n", None)
        run(f"ro:{dock}", line, denied, None)
        run(dock, line, "", line.encode())
        if name.read_bytes() != b"Ada\n":
            raise AssertionError("the guest changed its input")
        name.write_bytes(b"Ben\n")
        run(dock, "Boarding pass for Ben\n", denied, line.encode())
        print("WASI passed with no folder, read-only access, write access and an existing pass.")


if __name__ == "__main__":
    check()
