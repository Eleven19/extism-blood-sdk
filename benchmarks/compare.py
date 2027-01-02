"""Compare independent release runs for the same host and workload."""

import argparse
import json
import os
from pathlib import Path
from statistics import median

from run import ALLOCATIONS, TIMINGS


CONDITIONS = ("os", "machine", "target", "blood", "wasmtime", "build", "blood_cpu",
              "blood_threads", "warmups", "batch_requests", "echo_bytes")
GROUPS = {
    "timings": (TIMINGS, "samples", ("median_ns", "p95_ns")),
    "allocations": (ALLOCATIONS, "calls", ("heap_allocs", "heap_bytes", "buffer_copies")),
}


def validate(report):
    for key in CONDITIONS:
        if report["conditions"][key] in ("", None):
            raise ValueError(f"Missing condition {key}")
    runs = report["runs"]
    if len(runs) < 3:
        raise ValueError("Each report needs at least three runs")
    for run in runs:
        for group, (cases, count, fields) in GROUPS.items():
            if set(run[group]) != cases:
                raise ValueError(f"Unexpected cases in {group}")
            for name, row in run[group].items():
                if any(type(row[k]) is not int or row[k] < 0 for k in (count, *fields)):
                    raise ValueError(f"Invalid measurement for {name}")
                if not row[count] or row[count] != runs[0][group][name][count]:
                    raise ValueError(f"Inconsistent {count} for {name}")
                if group == "timings" and not 0 < row["median_ns"] <= row["p95_ns"]:
                    raise ValueError(f"Invalid percentiles for {name}")


def compare(base, current):
    validate(base)
    validate(current)
    differences = [k for k in CONDITIONS if base["conditions"][k] != current["conditions"][k]]
    if differences:
        raise ValueError("Different test conditions for " + ", ".join(differences))
    alerts = []
    for group, (cases, count, fields) in GROUPS.items():
        for case in sorted(cases):
            before = [r[group][case] for r in base["runs"]]
            after = [r[group][case] for r in current["runs"]]
            if before[0][count] != after[0][count]:
                raise ValueError(f"Different {count} for {case}")
            for field in fields:
                values = [r[field] for r in before]
                center = median(values)
                observed = median(r[field] for r in after)
                limit = max(values)
                if group == "timings":
                    deviation = median(abs(v - center) for v in values)
                    limit = max(limit, center * 1.20, center + 4 * deviation)
                if observed > limit:
                    alerts.append(f"{case} {field} increased from {center:g} to {observed:g} "
                                  f"(limit {limit:g})")
    return alerts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("--advisory", action="store_true", help="Warn and return success on increases")
    args = parser.parse_args()
    try:
        base, current = (json.loads(p.read_text(encoding="utf-8")) for p in (args.baseline, args.current))
        alerts = compare(base, current)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.error(str(error))
    prefix = "::warning::" if os.environ.get("GITHUB_ACTIONS") else "Warning: "
    for key in ("processor", "logical_cpus", "os_version"):
        if base["conditions"].get(key) != current["conditions"].get(key):
            print(f"{prefix}Host {key} changed. Verify timing changes on the same machine.")
    for alert in alerts:
        print(prefix + alert)
    print(f"Compared {len(TIMINGS)} timing and {len(ALLOCATIONS)} allocation cases. "
          f"Found {len(alerts)} increases above the limits.")
    return 1 if alerts and not args.advisory else 0


if __name__ == "__main__":
    raise SystemExit(main())
