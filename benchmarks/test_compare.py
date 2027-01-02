import unittest

from compare import ALLOCATIONS, CONDITIONS, TIMINGS, compare


def report(times=(90, 100, 110, 100, 100)):
    return {
        "conditions": dict.fromkeys(CONDITIONS, "same"),
        "runs": [{
            "timings": {k: dict(samples=51, median_ns=t, p95_ns=200) for k in TIMINGS},
            "allocations": {k: dict(calls=100, heap_allocs=100, heap_bytes=500, buffer_copies=0)
                            for k in ALLOCATIONS},
        } for t in times],
    }


class CompareTests(unittest.TestCase):
    def test_noise_and_single_spike(self):
        self.assertEqual(compare(report(), report((100, 200, 120))), [])
        self.assertEqual(compare(report((60, 100, 140)), report((150, 150, 150))), [])

    def test_sustained_increases(self):
        changed = report()
        for run in changed["runs"]:
            run["timings"]["open"].update(median_ns=121, p95_ns=250)
            run["allocations"]["text_4"]["buffer_copies"] = 1
        self.assertEqual(len(compare(report(), changed)), 3)
        self.assertEqual(compare(changed, report()), [])

    def test_incompatible_inputs(self):
        changed = report()
        changed["conditions"]["machine"] = "emulator"
        with self.assertRaisesRegex(ValueError, "machine"):
            compare(report(), changed)
        with self.assertRaisesRegex(ValueError, "three"):
            compare(report(), report((100,)))
        changed = report()
        changed["runs"][1]["timings"]["pool"]["samples"] = 1
        with self.assertRaisesRegex(ValueError, "samples"):
            compare(report(), changed)
        changed["runs"][0]["timings"].pop("open")
        with self.assertRaisesRegex(ValueError, "cases"):
            compare(report(), changed)
