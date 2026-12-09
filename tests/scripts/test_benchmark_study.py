import importlib.util
import unittest
from pathlib import Path


MODULE_PATH = Path(__file__).parents[2] / "scripts" / "run_benchmark_study.py"
SPEC = importlib.util.spec_from_file_location("benchmark_study", MODULE_PATH)
benchmark_study = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(benchmark_study)


class BenchmarkStudyValidationTests(unittest.TestCase):
    def test_metadata_tracks_the_packages_installed_by_the_workflow(self):
        self.assertEqual(
            benchmark_study.PACKAGE_NAMES,
            ("cmake", "ninja-build", "pkg-config", "libdw-dev",
             "libmimalloc-dev", "libjemalloc-dev", "libclang-rt-18-dev"),
        )

    def test_metadata_separates_installed_and_absent_package_names(self):
        installed, absent = benchmark_study.package_inventory({
            "libdw-dev": "0.194-4", "libclang-rt-18-dev": None,
        })
        self.assertEqual(installed, {"libdw-dev": "0.194-4"})
        self.assertEqual(absent, ["libclang-rt-18-dev"])

    def test_accepts_matching_request_cache_logical_results(self):
        result = {
            "workload": {"operation": "request-cache-insert-lookup-update-evict",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 2},
            "results": [
                {"allocator": name, "runs": [
                    {"elapsed_ns": 100, "requests_per_second": 100_000,
                     "request_count": 10, "allocation_count": 21,
                     "eviction_count": 2, "checksum": 123},
                    {"elapsed_ns": 110, "requests_per_second": 90_909,
                     "request_count": 10, "allocation_count": 21,
                     "eviction_count": 2, "checksum": 123},
                ]}
                for name in ("system_malloc", "memguard")
            ],
        }
        benchmark_study.validate_result(result, "request-cache", ["system_malloc", "memguard"],
                                        iterations=10, threads=1, repeats=2)

    def test_rejects_mismatched_request_cache_checksum(self):
        result = {
            "workload": {"operation": "request-cache-insert-lookup-update-evict",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": "system_malloc", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 21,
                    "eviction_count": 2, "checksum": 123}]},
                {"allocator": "memguard", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 21,
                    "eviction_count": 2, "checksum": 124}]},
            ],
        }
        with self.assertRaisesRegex(ValueError, "logical results differ"):
            benchmark_study.validate_result(result, "request-cache", ["system_malloc", "memguard"],
                                            iterations=10, threads=1, repeats=1)

    def test_summary_reports_repeat_spread_without_a_threshold(self):
        summary = benchmark_study.summarize_rates([10.0, 20.0, 30.0])
        self.assertEqual(summary["median_per_second"], 20.0)
        self.assertEqual(summary["minimum_per_second"], 10.0)
        self.assertEqual(summary["maximum_per_second"], 30.0)
        self.assertEqual(summary["max_over_min"], 3.0)
        self.assertIn("coefficient_of_variation", summary)


if __name__ == "__main__":
    unittest.main()
