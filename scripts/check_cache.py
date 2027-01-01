"""Start two hosts with one new cache and check the next open."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile
from threading import Barrier


ROOT = Path(__file__).resolve().parents[1]
FLAGS = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0


def check():
    host = ROOT / "dist" / ("cache_host.exe" if os.name == "nt" else "cache_host")
    host.parent.mkdir(exist_ok=True)
    subprocess.run(["blood", "build", "programs.cache.main", "-o", host],
                   cwd=ROOT, check=True, creationflags=FLAGS)
    with tempfile.TemporaryDirectory(prefix="extism-cache-") as tmp:
        work = Path(tmp).resolve()

        def run(directory):
            return subprocess.run([host, directory], cwd=work, capture_output=True,
                                  text=True, creationflags=FLAGS)

        start = Barrier(2)
        cache = work / "boat trips" / ("Ada's café" if os.name == "nt" else '"Ada"\\café')

        def first_open():
            start.wait()
            return run(cache)

        with ThreadPoolExecutor(max_workers=2) as pool:
            hosts = [pool.submit(first_open) for _ in range(2)]
            results = [host_run.result() for host_run in hosts]
        settings = cache / "cache.toml"
        settings.write_bytes(b"host settings")
        for result in results + [run(cache)]:
            if result.returncode or result.stdout != "Check passed.\n":
                raise AssertionError(result)
        if settings.read_bytes() != b"host settings":
            raise AssertionError("The cache changed a host file")
        modules = cache / "extism-wasmtime" / "modules"
        if not any(path.is_file() and path.stat().st_size for path in modules.rglob("*")):
            raise AssertionError("Wasmtime did not save any compiled code")
        if list(cache.glob(".extism-*")):
            raise AssertionError("The SDK left a temporary settings file")

        if os.name == "posix" and os.geteuid() != 0:
            cache.chmod(0o500)
            try:
                result = run(cache)
                if result.returncode != 1 or "cache directory" not in result.stderr:
                    raise AssertionError(result)
            finally:
                cache.chmod(0o700)
        print("Two hosts shared a new cache. A third host opened it again.")


if __name__ == "__main__":
    check()
