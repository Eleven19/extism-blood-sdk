"""Check the published measurements against the native reports."""

import json
from statistics import median
import unittest

from compare import validate
from run import ALLOCATIONS, ROOT, TIMINGS


class PublishedResults(unittest.TestCase):
    def test_native_reports_and_tables(self):
        page = (ROOT / "docs/performance.md").read_text(encoding="utf-8")
        runs = []
        for runner, machine in (("Linux", "x86_64"), ("macOS", "arm64"), ("Windows", "x86_64")):
            path = ROOT / "benchmarks/baselines" / (runner + ".json")
            report = json.loads(path.read_text(encoding="utf-8"))
            validate(report)
            c = report["conditions"]
            self.assertFalse(c["modified"])
            self.assertEqual(c["runner"], runner)
            self.assertEqual(c["machine"].lower().replace("amd64", "x86_64"), machine)
            self.assertEqual(c["target"], machine)
            self.assertIn(c["commit"], page)
            self.assertIn(c["workflow_run"], page)
            self.assertEqual(len(report["runs"]), 5)
            runs.append(report["runs"])
        for name in TIMINGS:
            samples = {r["timings"][name]["samples"] for batch in runs for r in batch}
            self.assertEqual(len(samples), 1)
            values = [median(r["timings"][name]["median_ns"] for r in batch) for batch in runs]
            cells = " | ".join(f"{n:,}" for n in [samples.pop(), *values])
            self.assertIn(f"| `{name}` | {cells} |", page)
        for name in ALLOCATIONS:
            for batch in runs:
                for r in batch:
                    a = r["allocations"][name]
                    self.assertEqual(a["calls"], 100)
                    self.assertIn(f"| `{name}` | {a['heap_allocs']:,} | {a['heap_bytes']:,} |", page)
