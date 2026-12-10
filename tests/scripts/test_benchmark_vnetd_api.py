import importlib.util
import unittest
from pathlib import Path


MODULE_PATH = Path(__file__).parents[2] / "scripts" / "benchmark_vnetd_api.py"
SPEC = importlib.util.spec_from_file_location("benchmark_vnetd_api", MODULE_PATH)
benchmark = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(benchmark)


class StatefulVnetdBenchmarkTests(unittest.TestCase):
    def test_read_trace_rotates_through_list_network_and_endpoint_reads(self):
        self.assertEqual(
            [benchmark.stateful_read_path(index, 2, worker=0) for index in range(6)],
            [
                ("GET", "/v1/networks"),
                ("GET", "/v1/networks/benchmark-000"),
                ("GET", "/v1/networks/benchmark-000/endpoints"),
                ("GET", "/v1/networks"),
                ("GET", "/v1/networks/benchmark-001"),
                ("GET", "/v1/networks/benchmark-001/endpoints"),
            ],
        )

    def test_seed_mutations_stay_below_the_daemon_rate_limit(self):
        self.assertEqual(benchmark.seed_mutation_count(16, 3), 64)
        self.assertEqual(benchmark.seed_mutation_count(30, 3), 120)
        with self.assertRaisesRegex(ValueError, "120-request rate limit"):
            benchmark.seed_mutation_count(31, 3)

    def test_seed_configuration_is_deterministic_and_uses_unique_subnets(self):
        first = benchmark.stateful_network_config(2)
        second = benchmark.stateful_network_config(2)
        self.assertEqual(first, second)
        self.assertEqual(first["network"]["name"], "benchmark-002")
        self.assertEqual(first["network"]["cidr"], "10.64.2.0/24")
        self.assertEqual(first["subnets"][0]["cidr"], "10.64.2.0/25")

    def test_summary_rejects_different_stateful_results_between_backends(self):
        common = {
            "requests_per_second": 1.0,
            "latency_ns": {"median": 1, "p95": 1, "p99": 1},
            "initial_working_set_bytes": 1,
            "peak_working_set_bytes": 1,
            "pair": 1,
            "operation_counts": {"network_list": 1},
        }
        runs = [
            {**common, "backend": "system_malloc", "logical_checksum": "a"},
            {**common, "backend": "memguard", "logical_checksum": "b"},
        ]
        with self.assertRaisesRegex(RuntimeError, "mismatched logical_checksum"):
            benchmark.summarize(runs)


if __name__ == "__main__":
    unittest.main()
