"""Build the host benchmark once and save independent runs with their test conditions."""

import argparse
import csv
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
WINDOWS = os.name == "nt"
FLAGS = subprocess.CREATE_NO_WINDOW if WINDOWS else 0
TIMINGS = {
    "open", "cold_open", "cached_open", "instantiate", "pool", "pool_wait",
    "batch_pool_1", "batch_pool_4", "warm_call", "warm_metrics", "warm_trace",
}
ALLOCATIONS = {f"{kind}_{size}" for kind in ("bytes", "text", "json") for size in (4, 65536)}


def output(*args):
    return subprocess.run(args, cwd=ROOT, check=True, text=True, stdout=subprocess.PIPE,
                          env={**os.environ, "BLOOD_THREADS": "4"}, creationflags=FLAGS).stdout.strip()


def conditions():
    package = (ROOT / "core/package.blood").read_text(encoding="utf-8")
    versions = set(re.findall(r"wasmtime-v?(\d+\.\d+\.\d+)", package))
    if len(versions) != 1:
        raise ValueError("Expected one Wasmtime version across all targets")
    return {
        "utc": datetime.now(timezone.utc).isoformat(),
        "commit": output("git", "rev-parse", "HEAD"),
        "modified": bool(output("git", "status", "--porcelain")),
        "sdk": re.search(r'version: "([^"]+)"', package)[1],
        "wasmtime": versions.pop(),
        "blood": output("blood", "--version"),
        "os": platform.system(),
        "os_version": platform.version(),
        "machine": os.environ.get("PROCESSOR_ARCHITEW6432", platform.machine()),
        "target": "x86_64" if WINDOWS else platform.machine(),
        "processor": platform.processor(),
        "logical_cpus": os.cpu_count(),
        "runner": os.environ.get("RUNNER_OS", "local"),
        "runner_arch": os.environ.get("RUNNER_ARCH", "local"),
        "workflow_run": os.environ.get("GITHUB_RUN_ID", ""),
        "workflow_attempt": os.environ.get("GITHUB_RUN_ATTEMPT", ""),
        "blood_cpu": os.environ.get("BLOOD_CPU", "default"),
        "blood_threads": 4,
        "build": "release",
        "warmups": 5,
        "batch_requests": 16,
        "echo_bytes": 4,
    }


def parse(data, cases, fields):
    reader = csv.DictReader(data.splitlines())
    if reader.fieldnames != ["case", *fields]:
        raise ValueError("Unexpected benchmark header")
    results = {}
    for row in reader:
        name = row.pop("case")
        if name in results or name not in cases:
            raise ValueError(f"Unexpected benchmark case {name}")
        values = {key: int(value) for key, value in row.items()}
        if any(n < 0 for n in values.values()) or not values[fields[0]]:
            raise ValueError(f"Invalid measurements for {name}")
        if "median_ns" in values and values["median_ns"] > values["p95_ns"]:
            raise ValueError(f"Invalid percentiles for {name}")
        results[name] = values
    if cases != results.keys():
        raise ValueError(f"Missing benchmark cases {cases - results.keys()}")
    return results


def measure(host):
    with tempfile.TemporaryDirectory(prefix="extism-bench-") as tmp:
        cache = Path(tmp).resolve()
        data = output(host, "--cache-dir", cache)
        timings = parse(data, TIMINGS, ["samples", "median_ns", "p95_ns"])
        cold = list(cache.glob("cold-*"))
        if len(cold) != timings["cold_open"]["samples"] + 5:
            raise ValueError("Each cold open needs a separate cache")
        for directory in [*cold, cache / "warm"]:
            modules = directory / "extism-wasmtime" / "modules"
            if not any(p.is_file() and p.stat().st_size for p in modules.rglob("*")):
                raise ValueError(f"No compiled modules in {directory.name}")
    counts = parse(output(host, "--allocations"), ALLOCATIONS,
                   ["calls", "heap_allocs", "heap_bytes", "buffer_copies"])
    return {"timings": timings, "allocations": counts}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--output", type=Path, default=DIST / "benchmarks.json")
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")
    report = {"conditions": conditions(), "runs": []}
    DIST.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=DIST) as tmp:
        host = Path(tmp) / ("bench.exe" if WINDOWS else "bench")
        subprocess.run(["blood", "build", "--release", "host_bench.main", "-o", host],
                       cwd=ROOT, check=True, creationflags=FLAGS)
        for i in range(args.runs):
            print(f"Run {i + 1} of {args.runs}", flush=True)
            report["runs"].append(measure(host))
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {args.output}")


if __name__ == "__main__":
    main()
