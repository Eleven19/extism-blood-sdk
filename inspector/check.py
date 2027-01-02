"""Exercise the native inspector and its offline report without running the guest."""

import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FLAGS = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0


def check():
    with tempfile.TemporaryDirectory(prefix="extism-inspector-") as tmp:
        work = Path(tmp).resolve()
        binary = work / ("inspect.exe" if os.name == "nt" else "inspect")
        subprocess.run(["blood", "build", "inspector.main", "-o", binary], cwd=ROOT,
                       check=True, creationflags=FLAGS)

        def run(*args, status=0):
            process = subprocess.run([binary, "inspect", *args], cwd=work, capture_output=True,
                                     text=True, encoding="utf-8", creationflags=FLAGS)
            if process.returncode != status:
                raise AssertionError(process)
            return process.stdout

        ticket = ROOT / "docs/fixtures/ticket.wat"
        page = work / "ticket.html"
        data = run(ticket, "--json", "--html", page, status=1)
        report = json.loads(data)
        assert report["schemaVersion"] == 1 and report["mode"] == "extism"
        assert report["findings"][0]["code"] == "Missing"
        assert data == run(ticket, "--json", status=1)
        assert str(ROOT) not in data and "ticket.wat" not in data
        assert "Unresolved imports" in page.read_text(encoding="utf-8")
        assert "All imports matched." in run(ticket, "--block", "stamp")
        assert run(ticket, "--json", "--html", "-", status=2) == ""
        assert run(ticket, "--tui", "--json", status=2) == ""
        assert run(ticket, "--tui", "--html", "-", status=2) == ""
        # Non-TTY pipeline must never enter TUI implicitly.
        assert run(ticket, "--tui", status=2) == ""

        saved = work / "report.json"
        saved.write_text(data, encoding="utf-8")
        assert run("--from-report", saved, "--wasi", status=2) == ""
        run("--from-report", saved, "--html", saved, status=2)
        assert saved.read_text(encoding="utf-8") == data
        assert json.loads(run("--from-report", saved, "--json", status=1)) == report
        report["findings"][0]["detail"] = "<script>throw 1</script>"
        saved.write_text(json.dumps(report), encoding="utf-8")
        html = run("--from-report", saved, "--html", "-", status=1)
        assert "Imported JSON" in html and "<script" not in html and "&lt;script" in html
        assert "default-src 'none'" in html and "@media print" in html
        report["schemaVersion"] = 999
        saved.write_text(json.dumps(report), encoding="utf-8")
        original = page.read_bytes()
        run("--from-report", saved, "--html", page, status=2)
        assert page.read_bytes() == original

        lib = work / "math.wat"
        lib.write_text('(module (func (export "answer") (result i32) i32.const 42))')
        plain = json.loads(run(lib, "--json"))
        assert plain["mode"] == "wasm" and plain["modules"][0]["exports"][0]["name"] == "answer"
        main = work / "main.wat"
        main.write_text('''(module (import "math" "answer" (func (result i32)))
                          (func $stop unreachable) (start $stop))''')
        linked = json.loads(run(main, "--module", "math", lib, "--json"))
        assert [m["name"] for m in linked["modules"]] == ["math", "main"]
        assert linked["mode"] == "extism" and not linked["findings"]
        main.write_text('(module (import "wasi_snapshot_preview1" "sched_yield" (func (result i32))))')
        assert "WasiDisabled" in run(main, "--mode", "extism", status=1)
        assert "All imports matched." in run(main, "--wasi")
        main.write_bytes(b"\0asm\1\0\0\0")
        assert json.loads(run(main, "--json"))["mode"] == "wasm"
        main.write_bytes(b"\0asm\1")
        run(main, status=2)
    print("Inspector checks passed for Wasm, WAT, links, WASI, JSON and offline HTML.")


if __name__ == "__main__":
    check()
