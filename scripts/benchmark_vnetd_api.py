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
            latencies, elapsed_seconds = workload(
                port, token, workers, requests_per_worker
            )
            sampler.stop()
            request_count = len(latencies)
            return {
                "backend": backend,
                "binary": str(binary),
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
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system-binary", type=Path, required=True)
    parser.add_argument("--memguard-binary", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--pairs", type=int, default=5)
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--requests-per-worker", type=int, default=1000)
    args = parser.parse_args()
    for binary in (args.system_binary, args.memguard_binary):
        if not binary.is_file():
            parser.error(f"binary does not exist: {binary}")
    if args.pairs < 5 or not 1 <= args.workers <= 64 or args.requests_per_worker < 1:
        parser.error("use at least five pairs, 1-64 workers, and at least one request per worker")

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
        "workload": "vnetd_authenticated_get_networks",
        "memguard_profile": os.environ.get("MEMGUARD_BENCHMARK_PROFILE", "not declared"),
        "application_scope": "vNET control-plane HTTP and SQLite path; no Linux dataplane traffic",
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
