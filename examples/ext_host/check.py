"""Verify the Morphir-inspired extension host CLI example end to end."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parent.parent.parent
EXAMPLE = ROOT / "examples" / "ext_host"
FLAGS = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0


def run(args):
    result = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, creationflags=FLAGS)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise SystemExit(f"command failed ({result.returncode}): {' '.join(map(str, args))}")
    return result.stdout


def main():
    with tempfile.TemporaryDirectory(prefix="ext-host-check-", ignore_cleanup_errors=True) as tmp:
        exe = Path(tmp) / ("ext_host.exe" if os.name == "nt" else "ext_host")
        run(["blood", "build", "ext_host.main", "-o", str(exe)])

        plugins = EXAMPLE / "plugins"
        candidates = EXAMPLE / "candidates"

        # 1. Discover and register in dependency order.
        listed = run([str(exe), "list", str(plugins)])
        lines = [line.strip() for line in listed.strip().splitlines() if line.strip()]
        assert lines[0].startswith("ID\tVERSION\tCONTRACT"), lines
        ids = [line.split("\t")[0] for line in lines[1:]]
        assert ids[0] == "normalize", f"expected normalize first, got {ids}"
        assert set(ids) == {"normalize", "lint", "codegen"}, f"unexpected ids: {ids}"

        # 2. Typed JSON call to codegen extension.
        ran = run([str(exe), "run", str(plugins), "codegen", "Morphir.SDK", "Order", "Order", "Trade"])
        assert '"plugin":"codegen"' in ran and '"version":"1.0.0"' in ran, ran
        assert "v1.0.0" in ran, ran

        # 3. Live replacement: reject bad contract, drain in-flight v1 call, switch new calls to v1.1.0.
        replaced = run([
            str(exe),
            "replace",
            str(plugins),
            "codegen",
            str(candidates / "codegen-bad-contract.wat"),
            str(candidates / "codegen-v1.1.0.wat"),
            "Morphir.SDK",
            "Order",
        ])
        for expected in (
            "active before: codegen@1.0.0 (gen 1)",
            "in-flight call started on gen 1",
            "rejected bad candidate:",
            "kept active: codegen@1.0.0 (gen 1)",
            "new call result: codegen@1.1.0 ->",
            "in-flight call finished: codegen@1.0.0 ->",
            "replacement drained: codegen@1.1.0 (gen 2, replacements 1)",
        ):
            assert expected in replaced, f"missing {expected!r} in:\n{replaced}"

        print("ok: extension host CLI (list, run, safe concurrent replace)")


if __name__ == "__main__":
    main()
