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
             "libmimalloc-dev", "libjemalloc-dev", "libclang-rt-18-dev", "libsqlite3-dev"),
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
                {"allocator": name,
                 "protection_profile": None if name == "system_malloc" else "performance", "runs": [
                    {"elapsed_ns": 100, "requests_per_second": 100_000,
                     "request_count": 10, "allocation_count": 21,
                     "eviction_count": 2, "update_count": 2, "checksum": 123},
                    {"elapsed_ns": 110, "requests_per_second": 90_909,
                     "request_count": 10, "allocation_count": 21,
                     "eviction_count": 2, "update_count": 2, "checksum": 123},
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
                {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 21,
                    "eviction_count": 2, "update_count": 2, "checksum": 123}]},
                {"allocator": "memguard", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 21,
                    "eviction_count": 2, "update_count": 2, "checksum": 124}]},
            ],
        }
        with self.assertRaisesRegex(ValueError, "logical results differ"):
            benchmark_study.validate_result(result, "request-cache", ["system_malloc", "memguard"],
                                            iterations=10, threads=1, repeats=1)

    def test_accepts_matching_route_index_application_workload(self):
        result = {
            "workload": {"operation": "route-config-index-build-lookup-update",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": name,
                 "protection_profile": None if name == "system_malloc" else "performance", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 520,
                    "eviction_count": 0, "update_count": 2, "checksum": 456}]}
                for name in ("system_malloc", "memguard")
            ],
        }
        benchmark_study.validate_result(result, "route-index", ["system_malloc", "memguard"],
                                        iterations=10, threads=1, repeats=1)

    def test_rejects_route_index_checksum_mismatch(self):
        result = {
            "workload": {"operation": "route-config-index-build-lookup-update",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 520,
                    "eviction_count": 0, "update_count": 2, "checksum": 456}]},
                {"allocator": "memguard", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 520,
                    "eviction_count": 0, "update_count": 2, "checksum": 457}]},
            ],
        }
        with self.assertRaisesRegex(ValueError, "logical results differ"):
            benchmark_study.validate_result(result, "route-index", ["system_malloc", "memguard"],
                                            iterations=10, threads=1, repeats=1)

    def test_accepts_sqlite_database_results_with_matching_logic(self):
        result = {
            "workload": {"operation": "sqlite-memory-insert-select-update-delete",
                         "database_engine": "SQLite", "database_mode": "in-memory",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": name,
                 "protection_profile": None if name == "system_malloc" else "performance", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 1615,
                    "eviction_count": 0, "update_count": 2, "checksum": 456}]}
                for name in ("system_malloc", "memguard")
            ],
        }
        benchmark_study.validate_result(result, "sqlite", ["system_malloc", "memguard"],
                                        iterations=10, threads=1, repeats=1)

    def test_rejects_sqlite_database_results_with_mismatched_checksum(self):
        result = {
            "workload": {"operation": "sqlite-memory-insert-select-update-delete",
                         "database_engine": "SQLite", "database_mode": "in-memory",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 1615,
                    "eviction_count": 0, "update_count": 2, "checksum": 456}]},
                {"allocator": "memguard", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 100, "requests_per_second": 100_000,
                    "request_count": 10, "allocation_count": 1615,
                    "eviction_count": 0, "update_count": 2, "checksum": 457}]},
            ],
        }
        with self.assertRaisesRegex(ValueError, "logical results differ"):
            benchmark_study.validate_result(result, "sqlite", ["system_malloc", "memguard"],
                                            iterations=10, threads=1, repeats=1)

    def test_accepts_fragmentation_workload_with_memguard_cache_counters(self):
        result = {
            "workload": {"operation": "alternating-medium-span-holes",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                    "elapsed_ns": 100, "fragmentation_probes_per_second": 100_000,
                    "request_count": 10, "allocation_count": 522,
                    "eviction_count": 0, "update_count": 0, "checksum": 456,
                    "allocator_fragmentation_at_staged_holes": None,
                    "payload_capacity_slack_sample": {
                        "allocation_count": 512, "requested_bytes": 10_000,
                        "usable_payload_bytes": 10_032, "payload_capacity_slack_bytes": 32}}]},
                {"allocator": "memguard", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 120, "fragmentation_probes_per_second": 83_333,
                    "request_count": 10, "allocation_count": 522,
                    "eviction_count": 0, "update_count": 0, "checksum": 456,
                    "allocator_fragmentation_at_staged_holes": {
                        "live_allocations": 256, "live_bytes": 2_500_000,
                        "span_fragmented_free_bytes": 1_000_000},
                    "payload_capacity_slack_sample": {
                        "allocation_count": 512, "requested_bytes": 10_000,
                        "usable_payload_bytes": 10_512, "payload_capacity_slack_bytes": 512}}]},
                {"allocator": "memguard_thread_cache", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 115, "fragmentation_probes_per_second": 86_956,
                    "request_count": 10, "allocation_count": 522,
                    "eviction_count": 0, "update_count": 0, "checksum": 456,
                    "allocator_fragmentation_at_staged_holes": {
                        "live_allocations": 256, "live_bytes": 2_500_000,
                        "span_fragmented_free_bytes": 1_000_000},
                    "payload_capacity_slack_sample": {
                        "allocation_count": 512, "requested_bytes": 10_000,
                        "usable_payload_bytes": 10_256, "payload_capacity_slack_bytes": 256}}]},
            ],
        }
        benchmark_study.validate_result(result, "fragmentation",
                                        ["system_malloc", "memguard", "memguard_thread_cache"],
                                        iterations=10, threads=1, repeats=1)
        result["results"][1]["runs"][0]["payload_capacity_slack_sample"]["payload_capacity_slack_bytes"] = 0
        with self.assertRaisesRegex(ValueError, "payload-capacity slack"):
            benchmark_study.validate_result(result, "fragmentation",
                                            ["system_malloc", "memguard", "memguard_thread_cache"],
                                            iterations=10, threads=1, repeats=1)

    def test_rejects_fragmentation_counters_for_system_allocator(self):
        result = {
            "workload": {"operation": "alternating-medium-span-holes",
                         "iterations": 10, "threads": 1, "total_operations_per_run": 10,
                         "repeats": 1},
            "results": [
                {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                    "elapsed_ns": 100, "fragmentation_probes_per_second": 100_000,
                    "request_count": 10, "allocation_count": 522,
                    "eviction_count": 0, "update_count": 0, "checksum": 456,
                    "allocator_fragmentation_at_staged_holes": {"span_fragmented_free_bytes": 5}}]},
                {"allocator": "memguard", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 120, "fragmentation_probes_per_second": 83_333,
                    "request_count": 10, "allocation_count": 522,
                    "eviction_count": 0, "update_count": 0, "checksum": 456,
                    "allocator_fragmentation_at_staged_holes": {
                        "live_allocations": 256, "live_bytes": 2_500_000,
                        "span_fragmented_free_bytes": 1_000_000}}]},
            ],
        }
        with self.assertRaisesRegex(ValueError, "must report null"):
            benchmark_study.validate_result(result, "fragmentation", ["system_malloc", "memguard"],
                                            iterations=10, threads=1, repeats=1)

    def test_accepts_backend_native_counters_without_cross_backend_aggregation(self):
        result = {
            "workload": {"operation": "alternating-medium-span-holes", "iterations": 10,
                         "threads": 1, "total_operations_per_run": 10, "repeats": 2},
            "results": [{"allocator": "mimalloc", "runs": [
                {"elapsed_ns": 100, "fragmentation_probes_per_second": 100000,
                 "request_count": 10, "allocation_count": 522, "eviction_count": 0,
                 "update_count": 0, "checksum": 1,
                 "allocator_fragmentation_at_staged_holes": None,
                 "allocator_native_stats_at_staged_holes": {
                     "backend": "mimalloc", "malloc_normal_current_bytes": 4096,
                     "malloc_huge_current_bytes": 0,
                     "reserved_current_bytes": None, "committed_current_bytes": 8192}},
                {"elapsed_ns": 100, "fragmentation_probes_per_second": 100000,
                 "request_count": 10, "allocation_count": 522, "eviction_count": 0,
                 "update_count": 0, "checksum": 1,
                 "allocator_fragmentation_at_staged_holes": None,
                 "allocator_native_stats_at_staged_holes": {
                     "backend": "mimalloc", "malloc_normal_current_bytes": 6144,
                     "malloc_huge_current_bytes": 0,
                     "reserved_current_bytes": None, "committed_current_bytes": 9216}},
            ]}],
        }
        benchmark_study.validate_result(result, "fragmentation", ["mimalloc"],
                                        iterations=10, threads=1, repeats=2)
        import json, tempfile
        with tempfile.TemporaryDirectory() as temporary_directory:
            benchmark_study._write_summary(Path(temporary_directory), [{
                "workload": "fragmentation", "threads": 1,
                "result": {"results": result["results"]},
            }], "Linux")
            summary = json.loads((Path(temporary_directory) / "summary.json").read_text())
        self.assertEqual(summary["rows"][0]["native_allocator_stats_available_repeats"], 2)
        self.assertEqual(summary["rows"][0]["mimalloc_malloc_normal_current_bytes_median"], 5120)
        self.assertIsNone(summary["rows"][0]["jemalloc_stats_allocated_bytes_median"])

    def test_rejects_native_stats_for_non_fragmentation_workload(self):
        result = {
            "workload": {"operation": "allocate-write-free", "iterations": 10,
                         "threads": 1, "total_operations_per_run": 10, "repeats": 1},
            "results": [{"allocator": "mimalloc", "runs": [{
                "elapsed_ns": 100, "allocation_free_pairs_per_second": 100000,
                "allocator_native_stats_at_staged_holes": None}]}],
        }
        with self.assertRaisesRegex(ValueError, "outside fragmentation"):
            benchmark_study.validate_result(result, "pair", ["mimalloc"],
                                            iterations=10, threads=1, repeats=1)
    def test_rejects_mislabelled_or_negative_backend_native_counters(self):
        result = {
            "workload": {"operation": "alternating-medium-span-holes", "iterations": 10,
                         "threads": 1, "total_operations_per_run": 10, "repeats": 1},
            "results": [{"allocator": "mimalloc", "runs": [{
                "elapsed_ns": 100, "fragmentation_probes_per_second": 100000,
                "request_count": 10, "allocation_count": 522, "eviction_count": 0,
                "update_count": 0, "checksum": 1,
                "allocator_fragmentation_at_staged_holes": None,
                "allocator_native_stats_at_staged_holes": {
                "backend": "jemalloc", "stats_allocated_bytes": -1}}]}],
        }
        with self.assertRaisesRegex(ValueError, "native allocator stats"):
            benchmark_study.validate_result(result, "fragmentation", ["mimalloc"],
                                            iterations=10, threads=1, repeats=1)
    def test_summary_reports_repeat_spread_without_a_threshold(self):
        summary = benchmark_study.summarize_rates([10.0, 20.0, 30.0])
        self.assertEqual(summary["median_per_second"], 20.0)
        self.assertEqual(summary["minimum_per_second"], 10.0)
        self.assertEqual(summary["maximum_per_second"], 30.0)
        self.assertEqual(summary["max_over_min"], 3.0)
        self.assertIn("coefficient_of_variation", summary)

    def test_summary_includes_payload_capacity_slack(self):
        import json
        import tempfile

        with tempfile.TemporaryDirectory() as temporary_directory:
            benchmark_study._write_summary(Path(temporary_directory), [{
                "workload": "fragmentation", "threads": 1, "result": {"results": [{
                    "allocator": "system_malloc", "protection_profile": None, "runs": [{
                        "fragmentation_probes_per_second": 10.0,
                        "payload_capacity_slack_sample": {
                            "requested_bytes": 1000, "payload_capacity_slack_bytes": 32},
                        "process_memory": {}, "allocator_memory": {},
                    }],
                }]},
            }], "Linux")
            summary = json.loads((Path(temporary_directory) / "summary.json").read_text())
            text = (Path(temporary_directory) / "summary.md").read_text()
        self.assertEqual(summary["rows"][0]["payload_capacity_slack_sample_available_repeats"], 1)
        self.assertEqual(summary["rows"][0]["payload_capacity_slack_bytes_median"], 32)
        self.assertIn("Payload slack bytes", text)

    def test_summary_includes_staged_process_residency(self):
        import json
        import tempfile

        with tempfile.TemporaryDirectory() as temporary_directory:
            benchmark_study._write_summary(Path(temporary_directory), [{
                "workload": "fragmentation", "threads": 1, "result": {"results": [{
                    "allocator": "system_malloc", "protection_profile": None, "runs": [
                        {"fragmentation_probes_per_second": 10.0,
                         "staged_process_residency": {"resident_delta_bytes": value},
                         "process_memory": {}, "allocator_memory": {}}
                        for value in (300, -100, 100)
                    ],
                }]},
            }], "Linux")
            summary = json.loads((Path(temporary_directory) / "summary.json").read_text())
            text = (Path(temporary_directory) / "summary.md").read_text()
        self.assertEqual(summary["rows"][0]["staged_process_residency_available_repeats"], 3)
        self.assertEqual(summary["rows"][0]["staged_process_resident_delta_bytes_median"], 100)
        self.assertIn("Staged process RSS Δ (MiB)", text)

    def test_summary_reports_cache_on_off_throughput_ratio(self):
        import json
        import tempfile

        with tempfile.TemporaryDirectory() as temporary_directory:
            benchmark_study._write_summary(Path(temporary_directory), [{
                "workload": "pair", "threads": 1, "result": {"results": [
                    {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                        "allocation_free_pairs_per_second": 100.0, "process_memory": {},
                        "allocator_memory": {},
                    }]},
                    {"allocator": "memguard", "protection_profile": "performance", "runs": [{
                        "allocation_free_pairs_per_second": 50.0, "process_memory": {},
                        "allocator_memory": {},
                    }]},
                    {"allocator": "memguard_thread_cache", "protection_profile": "performance", "runs": [{
                        "allocation_free_pairs_per_second": 60.0, "process_memory": {},
                        "allocator_memory": {},
                    }]},
                ]},
            }], "Linux")
            summary = json.loads((Path(temporary_directory) / "summary.json").read_text())
        cached = next(row for row in summary["rows"]
                      if row["allocator"] == "memguard_thread_cache")
        self.assertEqual(cached["throughput_ratio_vs_memguard_uncached"], 1.2)

    def test_cmake_cache_metadata_reads_visual_studio_toolchain_fields(self):
        import tempfile

        with tempfile.TemporaryDirectory() as temporary_directory:
            build = Path(temporary_directory)
            (build / "Release").mkdir()
            compiler_directory = build / "CMakeFiles" / "4.4.4"
            compiler_directory.mkdir(parents=True)
            (compiler_directory / "CMakeCXXCompiler.cmake").write_text(
                'set(CMAKE_CXX_COMPILER "C:/VS/VC/bin/cl.exe")\n'
                'set(CMAKE_CXX_COMPILER_ID "MSVC")\n'
                'set(CMAKE_CXX_COMPILER_VERSION "19.44.35230.0")\n',
                encoding="utf-8",
            )
            (build / "CMakeCache.txt").write_text(
                "CMAKE_BUILD_TYPE:STRING=\n",
                encoding="utf-8",
            )
            values = benchmark_study._cmake_cache_values(build / "Release" / "memguard.exe")
        self.assertEqual(values["CMAKE_CXX_COMPILER_ID"], "MSVC")
        self.assertEqual(values["CMAKE_CXX_COMPILER_VERSION"], "19.44.35230.0")
        self.assertEqual(values["CMAKE_CXX_COMPILER"], "C:/VS/VC/bin/cl.exe")

    def test_windows_default_allocator_set_needs_no_optional_packages(self):
        self.assertEqual(benchmark_study.WINDOWS_ALLOCATORS,
                         ("system_malloc", "memguard", "memguard_thread_cache", "memguard_balanced"))
        self.assertEqual(
            benchmark_study.LINUX_ALLOCATORS,
            ("system_malloc", "memguard", "memguard_thread_cache", "memguard_balanced", "mimalloc", "jemalloc"),
        )

    def test_rejects_memguard_allocator_with_mismatched_profile(self):
        result = {
            "workload": {"operation": "allocate-write-free", "iterations": 10,
                         "threads": 1, "repeats": 1, "total_operations_per_run": 10},
            "results": [
                {"allocator": "system_malloc", "protection_profile": None, "runs": [{
                    "elapsed_ns": 100, "allocation_free_pairs_per_second": 100.0,
                }]},
                {"allocator": "memguard_balanced", "protection_profile": "performance", "runs": [{
                    "elapsed_ns": 200, "allocation_free_pairs_per_second": 50.0,
                }]},
            ],
        }
        with self.assertRaisesRegex(ValueError, "incorrect protection profile"):
            benchmark_study.validate_result(
                result, "pair", ["system_malloc", "memguard_balanced"], 10, 1, 1)

    def test_summary_identifies_native_platform_without_timing_claims(self):
        import tempfile

        scenario = {
            "workload": "pair",
            "threads": 1,
            "result": {"results": [{
                "allocator": "system_malloc",
                "protection_profile": None,
                "sample_count": 10,
                "latency_ns": {"p50_ns": 20, "p95_ns": 30, "p99_ns": 40},
                "runs": [{"allocation_free_pairs_per_second": 10.0,
                          "elapsed_ns": 100,
                          "process_memory": {"peak_rss_bytes": 2 * 1024 * 1024},
                          "allocator_version": "unknown"}],
            }, {
                "allocator": "memguard",
                "protection_profile": "performance",
                "sample_count": 10,
                "latency_ns": {"p50_ns": 25, "p95_ns": 35, "p99_ns": 45},
                "runs": [{"allocation_free_pairs_per_second": 12.0,
                          "elapsed_ns": 90,
                          "process_memory": {"peak_rss_bytes": 3 * 1024 * 1024},
                          "allocator_memory": {
                              "reserved_virtual_bytes_after_run": 4 * 1024 * 1024,
                              "span_fragmented_free_bytes_after_run": 5 * 1024 * 1024,
                              "reserved_overhead_and_free_estimate_bytes_after_run": 6 * 1024 * 1024,
                          },
                          "allocator_version": "1.0"}],
            }]},
        }
        with tempfile.TemporaryDirectory() as temporary_directory:
            output = Path(temporary_directory)
            benchmark_study._write_summary(output, [scenario], "Windows")
            summary = (output / "summary.md").read_text(encoding="utf-8")
            summary_json = __import__("json").loads((output / "summary.json").read_text(encoding="utf-8"))
        self.assertIn("# Native Windows allocator benchmark study", summary)
        self.assertIn("1.20x", summary)
        self.assertIn("do not establish DESIGN.md performance targets", summary)
        self.assertEqual(summary_json["rows"][1]["throughput_ratio_vs_system_malloc"], 1.2)
        self.assertEqual(summary_json["rows"][1]["protection_profile"], "performance")
        self.assertAlmostEqual(summary_json["rows"][1]["throughput_change_percent_vs_system_malloc"], 20.0)
        self.assertEqual(summary_json["rows"][1]["latency_p95_ns"], 35)
        self.assertEqual(summary_json["rows"][1]["process_peak_rss_bytes_median"], 3 * 1024 * 1024)
        self.assertEqual(summary_json["rows"][1]["allocator_reserved_virtual_bytes_median"], 4 * 1024 * 1024)
        self.assertIn("25 / 35 / 45", summary)
        self.assertIn("Performance", summary)
        self.assertIn("4.00", summary)


if __name__ == "__main__":
    unittest.main()
