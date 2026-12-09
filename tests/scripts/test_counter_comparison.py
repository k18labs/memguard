import importlib.util
import unittest
from pathlib import Path


MODULE_PATH = Path(__file__).parents[2] / "scripts" / "compare_allocator_revisions.py"
SPEC = importlib.util.spec_from_file_location("counter_comparison", MODULE_PATH)
counter_comparison = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(counter_comparison)


def result(workload="request-cache", iterations=20, threads=2, checksum=123):
    operation = {
        "pair": "allocate-write-free",
        "churn": "live-set-churn",
        "request-cache": "request-cache-insert-lookup-update-evict",
    }[workload]
    data = {
        "workload": {"operation": operation, "iterations": iterations, "threads": threads,
                     "total_operations_per_run": iterations * threads, "repeats": 1},
        "results": [],
    }
    for allocator in ("system_malloc", "memguard"):
        data["results"].append({
            "allocator": allocator,
            "runs": [{"elapsed_ns": 100, "request_count": iterations * threads, "allocation_count": 45,
                      "eviction_count": 5, "checksum": checksum}],
        })
    return data


class CounterComparisonTests(unittest.TestCase):
    def test_accepts_matching_workload_inputs_and_checksums(self):
        counter_comparison.validate_comparison_pair(result(), result())

    def test_rejects_different_workload_inputs(self):
        with self.assertRaisesRegex(ValueError, "workload inputs differ"):
            counter_comparison.validate_comparison_pair(result(), result(iterations=21))

    def test_rejects_different_request_cache_checksums(self):
        with self.assertRaisesRegex(ValueError, "logical counts or checksums differ"):
            counter_comparison.validate_comparison_pair(result(), result(checksum=456))

    def test_summarizes_repeat_rates(self):
        summary = counter_comparison.summarize_rates([10.0, 2.0, 7.0, 4.0])
        self.assertEqual(summary["median_per_second"], 5.5)
        self.assertEqual(summary["minimum_per_second"], 2.0)
        self.assertEqual(summary["maximum_per_second"], 10.0)
        self.assertEqual(summary["sample_count"], 4)


if __name__ == "__main__":
    unittest.main()