#!/usr/bin/env python3
"""Paired system-vs-Memguard benchmark of vNET's real control-plane daemon."""

from __future__ import annotations

import argparse
import concurrent.futures
import ctypes
import hashlib
import http.client
import json
import math
import os
import platform
import secrets
import socket
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path
from typing import Any


def percentile(values: list[int], quantile: float) -> int:
    ordered = sorted(values)
    return ordered[max(0, math.ceil(quantile * len(ordered)) - 1)]


class ProcessMemory:
    def __init__(self, pid: int) -> None:
        self.pid = pid
        self._handle: Any = None
        self._windows_api: Any = None
        if os.name == "nt":
            from ctypes import wintypes

            class Counters(ctypes.Structure):
                _fields_ = [
                    ("cb", wintypes.DWORD),
                    ("PageFaultCount", wintypes.DWORD),
                    ("PeakWorkingSetSize", ctypes.c_size_t),
                    ("WorkingSetSize", ctypes.c_size_t),
                    ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                    ("QuotaPagedPoolUsage", ctypes.c_size_t),
                    ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                    ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                    ("PagefileUsage", ctypes.c_size_t),
                    ("PeakPagefileUsage", ctypes.c_size_t),
                    ("PrivateUsage", ctypes.c_size_t),
                ]

            kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
            psapi = ctypes.WinDLL("psapi", use_last_error=True)
            kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
            kernel32.OpenProcess.restype = wintypes.HANDLE
            kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
            psapi.GetProcessMemoryInfo.argtypes = [
                wintypes.HANDLE,
                ctypes.POINTER(Counters),
                wintypes.DWORD,
            ]
            psapi.GetProcessMemoryInfo.restype = wintypes.BOOL
            handle = kernel32.OpenProcess(0x0400 | 0x0010, False, pid)
            if not handle:
                raise OSError(ctypes.get_last_error(), "OpenProcess failed")
            self._handle = handle
            self._windows_api = (kernel32, psapi, Counters)

    def rss_bytes(self) -> int | None:
        if self._windows_api:
            kernel32, psapi, counters_type = self._windows_api
            counters = counters_type()
            counters.cb = ctypes.sizeof(counters)
            if not psapi.GetProcessMemoryInfo(
                self._handle, ctypes.byref(counters), counters.cb
            ):
                raise OSError(ctypes.get_last_error(), "GetProcessMemoryInfo failed")
            return int(counters.WorkingSetSize)
        status_path = Path(f"/proc/{self.pid}/status")
        try:
            for line in status_path.read_text(encoding="ascii").splitlines():
                if line.startswith("VmRSS:"):
                    return int(line.split()[1]) * 1024
        except (FileNotFoundError, ProcessLookupError):
            return None
        return None

    def close(self) -> None:
        if self._handle:
            self._windows_api[0].CloseHandle(self._handle)
            self._handle = None


class MemorySampler:
    def __init__(self, process_memory: ProcessMemory) -> None:
        self._memory = process_memory
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._sample, daemon=True)
        initial = process_memory.rss_bytes()
        if initial is None:
            raise RuntimeError("could not read process working set")
        self.initial_bytes = initial
        self.peak_bytes = initial

    def start(self) -> None:
        self._thread.start()

    def _sample(self) -> None:
        while not self._stop.wait(0.005):
            value = self._memory.rss_bytes()
            if value is not None:
                self.peak_bytes = max(self.peak_bytes, value)

    def stop(self) -> None:
        self._stop.set()
        self._thread.join()
        value = self._memory.rss_bytes()
        if value is not None:
            self.peak_bytes = max(self.peak_bytes, value)


def choose_port() -> int:
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def request_once(port: int, token: str, timeout: float = 1.0) -> tuple[int, bytes]:
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    try:
        connection.request(
            "GET", "/v1/networks", headers={"Authorization": f"Bearer {token}"}
        )
        response = connection.getresponse()
        return response.status, response.read()
    finally:
        connection.close()


def seed_mutation_count(network_count: int, endpoints_per_network: int) -> int:
    if not 1 <= network_count <= 255 or not 1 <= endpoints_per_network <= 4:
        raise ValueError("state size must use 1-255 networks and 1-4 endpoints per network")
    mutations = network_count * (1 + endpoints_per_network)
    if mutations > 120:
        raise ValueError("state seed exceeds vNET's 120-request rate limit")
    return mutations


def stateful_network_config(index: int) -> dict[str, Any]:
    if not 0 <= index < 256:
        raise ValueError("network index must be between 0 and 255")
    prefix = f"10.64.{index}"
    return {
        "network": {
            "name": f"benchmark-{index:03d}",
            "cidr": f"{prefix}.0/24",
            "default_policy": "deny",
            "encryption": "wireguard",
        },
        "subnets": [{"name": "frontend", "cidr": f"{prefix}.0/25"}],
    }


def stateful_read_path(index: int, network_count: int, worker: int = 0) -> tuple[str, str]:
    if network_count < 1 or worker < 0 or index < 0:
        raise ValueError("read trace index, worker, and network count must be valid")
    operation = index % 3
    network_index = (index // 3 + worker) % network_count
    if operation == 0:
        return "GET", "/v1/networks"
    name = f"benchmark-{network_index:03d}"
    if operation == 1:
        return "GET", f"/v1/networks/{name}"
    return "GET", f"/v1/networks/{name}/endpoints"


def api_request(
    connection: http.client.HTTPConnection,
    token: str,
    method: str,
    path: str,
    payload: dict[str, Any] | None = None,
    if_match: str | None = None,
) -> tuple[int, dict[str, str], bytes]:
    headers = {"Authorization": f"Bearer {token}"}
    body = None
    if payload is not None:
        headers["Content-Type"] = "application/json"
        body = json.dumps(payload, separators=(",", ":")).encode("utf-8")
    if if_match is not None:
        headers["If-Match"] = if_match
    connection.request(method, path, body=body, headers=headers)
    response = connection.getresponse()
    return response.status, {key.lower(): value for key, value in response.getheaders()}, response.read()


def seed_state(
    port: int, token: str, network_count: int, endpoints_per_network: int
) -> None:
    seed_mutation_count(network_count, endpoints_per_network)
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    try:
        for network_index in range(network_count):
            config = stateful_network_config(network_index)
            name = config["network"]["name"]
            status, headers, body = api_request(
                connection, token, "POST", "/v1/networks", config
            )
            if status != 202 or "etag" not in headers:
                raise RuntimeError(f"network seed failed ({status}): {body[:200]!r}")
            revision = headers["etag"]
            for endpoint_index in range(endpoints_per_network):
                endpoint = {
                    "subnet": "frontend",
                    "name": f"endpoint-{endpoint_index:02d}",
                }
                status, headers, body = api_request(
                    connection, token, "POST",
                    f"/v1/networks/{name}/endpoints", endpoint, revision,
                )
                if status != 201 or "etag" not in headers:
                    raise RuntimeError(f"endpoint seed failed ({status}): {body[:200]!r}")
                revision = headers["etag"]
    finally:
        connection.close()


def wait_ready(process: subprocess.Popen[Any], port: int, token: str, log_path: Path) -> None:
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(
                f"vnetd exited with {process.returncode}; log: {log_path.read_text(errors='replace')}"
            )
        try:
            status, _ = request_once(port, token)
            if status == 200:
                return
        except (OSError, http.client.HTTPException):
            pass
        time.sleep(0.05)
    raise TimeoutError(f"vnetd did not become ready; log: {log_path.read_text(errors='replace')}")


def workload(port: int, token: str, workers: int, requests_per_worker: int) -> tuple[list[int], float]:
    barrier = threading.Barrier(workers + 1)
    latencies: list[list[int]] = [[] for _ in range(workers)]
    failures: list[str] = []

    def run_worker(worker: int) -> None:
        connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        try:
            barrier.wait()
            for _ in range(requests_per_worker):
                started = time.perf_counter_ns()
                connection.request(
                    "GET", "/v1/networks", headers={"Authorization": f"Bearer {token}"}
                )
                response = connection.getresponse()
                body = response.read()
                elapsed = time.perf_counter_ns() - started
                try:
                    payload = json.loads(body)
                except json.JSONDecodeError as error:
                    raise RuntimeError(f"API returned invalid JSON: {error}") from error
                if (
                    response.status != 200
                    or not isinstance(payload, dict)
                    or payload.get("apiVersion") != "v1"
                    or not isinstance(payload.get("items"), list)
                ):
                    raise RuntimeError(
                        f"GET /v1/networks returned {response.status}: {body[:200]!r}"
                    )
                latencies[worker].append(elapsed)
        except Exception as error:  # propagate worker failures after every thread joins
            failures.append(f"worker {worker}: {error}")
        finally:
            connection.close()

    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as executor:
        futures = [executor.submit(run_worker, worker) for worker in range(workers)]
        started = time.perf_counter_ns()
        barrier.wait()
        for future in futures:
            future.result()
        elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
    if failures:
        raise RuntimeError("; ".join(failures))
    return [value for worker_values in latencies for value in worker_values], elapsed


def stateful_workload(
    port: int,
    token: str,
    workers: int,
    requests_per_worker: int,
    network_count: int,
    endpoints_per_network: int,
) -> tuple[list[int], float, dict[str, int], str]:
    barrier = threading.Barrier(workers + 1)
    latencies: list[list[int]] = [[] for _ in range(workers)]
    checksums: list[str] = [""] * workers
    operation_counts = {"network_list": 0, "network_get": 0, "endpoint_list": 0}
    count_lock = threading.Lock()
    failures: list[str] = []

    def run_worker(worker: int) -> None:
        connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        digest = hashlib.sha256()
        local_counts = {"network_list": 0, "network_get": 0, "endpoint_list": 0}
        try:
            barrier.wait()
            for index in range(requests_per_worker):
                method, path = stateful_read_path(index, network_count, worker)
                started = time.perf_counter_ns()
                status, _, body = api_request(connection, token, method, path)
                elapsed = time.perf_counter_ns() - started
                try:
                    payload = json.loads(body)
                except json.JSONDecodeError as error:
                    raise RuntimeError(f"API returned invalid JSON: {error}") from error
                operation = index % 3
                if operation == 0:
                    expected_names = [
                        f"benchmark-{network_index:03d}"
                        for network_index in range(network_count)
                    ]
                    items = payload.get("items") if isinstance(payload, dict) else None
                    names = [item.get("name") for item in items] if isinstance(items, list) else None
                    if status != 200 or payload.get("apiVersion") != "v1" or names != expected_names:
                        raise RuntimeError(f"GET {path} returned unexpected network state")
                    digest.update(json.dumps(names, separators=(",", ":")).encode())
                    local_counts["network_list"] += 1
                elif operation == 1:
                    network_index = (index // 3 + worker) % network_count
                    expected_name = f"benchmark-{network_index:03d}"
                    config = payload.get("config") if isinstance(payload, dict) else None
                    network = config.get("network") if isinstance(config, dict) else None
                    expected_revision = 1 + endpoints_per_network
                    if (status != 200 or payload.get("apiVersion") != "v1" or
                            not isinstance(network, dict) or network.get("name") != expected_name or
                            payload.get("revision") != expected_revision):
                        raise RuntimeError(f"GET {path} returned unexpected network state")
                    digest.update(f"{expected_name}:{expected_revision}".encode())
                    local_counts["network_get"] += 1
                else:
                    network_index = (index // 3 + worker) % network_count
                    expected_names = [
                        f"endpoint-{endpoint_index:02d}"
                        for endpoint_index in range(endpoints_per_network)
                    ]
                    items = payload.get("items") if isinstance(payload, dict) else None
                    names = sorted(item.get("name") for item in items) if isinstance(items, list) else None
                    if (status != 200 or names != expected_names or
                            any(not isinstance(item.get("address"), str) for item in items)):
                        raise RuntimeError(f"GET {path} returned unexpected endpoint state")
                    endpoint_state = sorted(
                        (item["name"], item["address"]) for item in items
                    )
                    digest.update(json.dumps(endpoint_state, separators=(",", ":")).encode())
                    local_counts["endpoint_list"] += 1
                latencies[worker].append(elapsed)
            checksums[worker] = digest.hexdigest()
            with count_lock:
                for name, value in local_counts.items():
                    operation_counts[name] += value
        except Exception as error:
            failures.append(f"worker {worker}: {error}")
        finally:
            connection.close()

    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as executor:
        futures = [executor.submit(run_worker, worker) for worker in range(workers)]
        started = time.perf_counter_ns()
        barrier.wait()
        for future in futures:
            future.result()
        elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
    if failures:
        raise RuntimeError("; ".join(failures))
    combined = hashlib.sha256("".join(checksums).encode()).hexdigest()
    return [value for worker_values in latencies for value in worker_values], elapsed, operation_counts, combined


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def run_one(
    backend: str,
    binary: Path,
    output_dir: Path,
    workers: int,
    requests_per_worker: int,
    env: dict[str, str],
    workload_name: str,
    network_count: int,
    endpoints_per_network: int,
) -> dict[str, Any]:
    run_dir = Path(tempfile.mkdtemp(prefix=f"vnetd-{backend}-", dir=output_dir))
    token = secrets.token_hex(32)
    token_file = run_dir / "api.token"
    token_file.write_text(token, encoding="ascii")
    if os.name == "posix":
        token_file.chmod(0o600)
    port = choose_port()
    database = run_dir / "vnet.db"
    log_path = run_dir / "vnetd.log"
    with log_path.open("w", encoding="utf-8", errors="replace") as log:
        process = subprocess.Popen(
            [
                str(binary),
                "--db",
                str(database),
                "--listen",
                f"127.0.0.1:{port}",
                "--api-token-file",
                str(token_file),
            ],
            stdout=log,
            stderr=subprocess.STDOUT,
            env=env,
        )
        memory: ProcessMemory | None = None
        try:
            wait_ready(process, port, token, log_path)
            if workload_name == "stateful-reads":
                seed_state(port, token, network_count, endpoints_per_network)
            status, body = request_once(port, token)
            warmup = json.loads(body)
            if (
                status != 200
                or not isinstance(warmup, dict)
                or warmup.get("apiVersion") != "v1"
                or not isinstance(warmup.get("items"), list)
            ):
                raise RuntimeError(f"warmup read failed: HTTP {status}, body={body[:200]!r}")
            memory = ProcessMemory(process.pid)
            sampler = MemorySampler(memory)
            sampler.start()
            if workload_name == "stateful-reads":
                latencies, elapsed_seconds, operation_counts, logical_checksum = stateful_workload(
                    port, token, workers, requests_per_worker,
                    network_count, endpoints_per_network,
                )
            else:
                latencies, elapsed_seconds = workload(
                    port, token, workers, requests_per_worker
                )
                operation_counts = None
                logical_checksum = None
            sampler.stop()
            request_count = len(latencies)
            result = {
                "backend": backend,
                "binary": binary.name,
                "binary_sha256": sha256(binary),
                "requests": request_count,
                "workers": workers,
                "elapsed_seconds": elapsed_seconds,
                "requests_per_second": request_count / elapsed_seconds,
                "latency_ns": {
                    "median": percentile(latencies, 0.50),
                    "p95": percentile(latencies, 0.95),
                    "p99": percentile(latencies, 0.99),
                },
                "initial_working_set_bytes": sampler.initial_bytes,
                "peak_working_set_bytes": sampler.peak_bytes,
                "log": log_path.relative_to(output_dir).as_posix(),
            }
            if operation_counts is not None:
                result["operation_counts"] = operation_counts
                result["logical_checksum"] = logical_checksum
            return result
        finally:
            if memory is not None:
                memory.close()
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)


def summarize(runs: list[dict[str, Any]]) -> dict[str, Any]:
    by_backend: dict[str, list[dict[str, Any]]] = {"system_malloc": [], "memguard": []}
    for run in runs:
        by_backend[run["backend"]].append(run)
    summary: dict[str, Any] = {}
    for backend, samples in by_backend.items():
        summary[backend] = {
            "requests_per_second_median": statistics.median(
                sample["requests_per_second"] for sample in samples
            ),
            "latency_ns_median": {
                field: int(statistics.median(sample["latency_ns"][field] for sample in samples))
                for field in ("median", "p95", "p99")
            },
            "initial_working_set_bytes_median": int(
                statistics.median(sample["initial_working_set_bytes"] for sample in samples)
            ),
            "peak_working_set_bytes_median": int(
                statistics.median(sample["peak_working_set_bytes"] for sample in samples)
            ),
        }
    summary["memguard_minus_system_initial_working_set_bytes"] = (
        summary["memguard"]["initial_working_set_bytes_median"]
        - summary["system_malloc"]["initial_working_set_bytes_median"]
    )
    summary["memguard_to_system_throughput_ratio"] = (
        summary["memguard"]["requests_per_second_median"]
        / summary["system_malloc"]["requests_per_second_median"]
    )
    by_pair: dict[int, dict[str, dict[str, Any]]] = {}
    for run in runs:
        by_pair.setdefault(run["pair"], {})[run["backend"]] = run
    paired_ratios = [
        pair["memguard"]["requests_per_second"]
        / pair["system_malloc"]["requests_per_second"]
        for pair in by_pair.values()
        if "memguard" in pair and "system_malloc" in pair
    ]
    summary["paired_throughput_ratio_median"] = statistics.median(paired_ratios)
    summary["paired_throughput_ratio_min"] = min(paired_ratios)
    summary["paired_throughput_ratio_max"] = max(paired_ratios)
    paired_rss_deltas = [
        pair["memguard"]["initial_working_set_bytes"]
        - pair["system_malloc"]["initial_working_set_bytes"]
        for pair in by_pair.values()
        if "memguard" in pair and "system_malloc" in pair
    ]
    summary["paired_initial_working_set_delta_bytes_median"] = int(
        statistics.median(paired_rss_deltas)
    )
    for pair_number, pair in by_pair.items():
        system_run = pair.get("system_malloc")
        memguard_run = pair.get("memguard")
        if system_run is None or memguard_run is None:
            raise RuntimeError(f"paired benchmark {pair_number} is missing a backend")
        for field in ("logical_checksum", "operation_counts"):
            if field in system_run or field in memguard_run:
                if system_run.get(field) != memguard_run.get(field):
                    raise RuntimeError(f"paired benchmark {pair_number} has mismatched {field}")
    stateful_runs = [run for run in runs if "logical_checksum" in run]
    if stateful_runs:
        if len(stateful_runs) != len(runs):
            raise RuntimeError("benchmark mixes stateful and empty-state workload results")
        if len({run["logical_checksum"] for run in stateful_runs}) != 1 or len(
            {json.dumps(run["operation_counts"], sort_keys=True) for run in stateful_runs}
        ) != 1:
            raise RuntimeError("stateful workload results differ across paired runs")
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system-binary", type=Path, required=True)
    parser.add_argument("--memguard-binary", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--pairs", type=int, default=5)
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--requests-per-worker", type=int, default=1000)
    parser.add_argument("--workload", choices=("get-networks", "stateful-reads"), default="get-networks")
    parser.add_argument("--networks", type=int, default=16)
    parser.add_argument("--endpoints-per-network", type=int, default=3)
    args = parser.parse_args()
    for binary in (args.system_binary, args.memguard_binary):
        if not binary.is_file():
            parser.error(f"binary does not exist: {binary}")
    if args.pairs < 5 or not 1 <= args.workers <= 64 or args.requests_per_worker < 1:
        parser.error("use at least five pairs, 1-64 workers, and at least one request per worker")
    if args.workload == "stateful-reads":
        try:
            seed_mutation_count(args.networks, args.endpoints_per_network)
        except ValueError as error:
            parser.error(str(error))

    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    runs: list[dict[str, Any]] = []
    for pair in range(args.pairs):
        order = (
            [("system_malloc", args.system_binary), ("memguard", args.memguard_binary)]
            if pair % 2 == 0
            else [("memguard", args.memguard_binary), ("system_malloc", args.system_binary)]
        )
        for backend, binary in order:
            result = run_one(
                backend,
                binary.resolve(),
                output.parent,
                args.workers,
                args.requests_per_worker,
                env,
                args.workload,
                args.networks,
                args.endpoints_per_network,
            )
            result["pair"] = pair + 1
            result["order"] = " -> ".join(name for name, _ in order)
            runs.append(result)
            print(
                f"pair {pair + 1}/{args.pairs}: {backend} "
                f"{result['requests_per_second']:.1f} req/s, "
                f"initial RSS {result['initial_working_set_bytes'] / (1024 * 1024):.2f} MiB",
                flush=True,
            )

    payload = {
        "schema_version": 1,
        "workload": (
            "vnetd_authenticated_stateful_control_plane_reads"
            if args.workload == "stateful-reads"
            else "vnetd_authenticated_get_networks"
        ),
        "memguard_profile": os.environ.get("MEMGUARD_BENCHMARK_PROFILE", "not declared"),
        "application_scope": (
            "vNET control-plane HTTP and SQLite reads over deterministic persisted network and endpoint state; no Linux dataplane traffic"
            if args.workload == "stateful-reads"
            else "vNET control-plane HTTP and SQLite path; no Linux dataplane traffic"
        ),
        "host": {
            "platform": platform.platform(),
            "machine": platform.machine(),
            "processor": platform.processor(),
            "python": sys.version,
            "runtime": os.environ.get("MEMGUARD_BENCHMARK_RUNTIME", "native"),
        },
        "configuration": {
            "pairs": args.pairs,
            "workers": args.workers,
            "requests_per_worker": args.requests_per_worker,
            "warmup_requests_per_process": 1,
            "sampling_interval_ms": 5,
            "seeded_networks": args.networks if args.workload == "stateful-reads" else 0,
            "seeded_endpoints_per_network": (
                args.endpoints_per_network if args.workload == "stateful-reads" else 0
            ),
            "read_operation_mix": (
                {"network_list": 1, "network_get": 1, "endpoint_list": 1}
                if args.workload == "stateful-reads" else None
            ),
        },
        "summary": summarize(runs),
        "runs": runs,
    }
    native_library = os.environ.get("MEMGUARD_NATIVE_LIBRARY")
    if native_library:
        library_path = Path(native_library).resolve()
        if not library_path.is_file():
            parser.error(f"native library does not exist: {library_path}")
        payload["memguard_native_library"] = {
            "filename": library_path.name,
            "sha256": sha256(library_path),
        }
    output.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {output}")
    print(json.dumps(payload["summary"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
