#!/usr/bin/env python3
"""Run a bounded native allocator comparison and retain raw JSON."""

from __future__ import annotations

import argparse
import json
import math
import os
import platform
import re
import shutil
import signal
import statistics
import subprocess
import sys
import time
from pathlib import Path
from typing import Any


LINUX_ALLOCATORS = (
    "system_malloc", "memguard", "memguard_thread_cache", "memguard_balanced", "mimalloc", "jemalloc",
)
WINDOWS_ALLOCATORS = (
    "system_malloc", "memguard", "memguard_thread_cache", "memguard_balanced",
)
MEMGUARD_ALLOCATORS = {"memguard", "memguard_thread_cache", "memguard_balanced"}
MEMGUARD_CACHE_ALLOCATORS = {"memguard_thread_cache"}
PACKAGE_NAMES = (
    "cmake", "ninja-build", "pkg-config", "libdw-dev",
    "libmimalloc-dev", "libjemalloc-dev", "libclang-rt-18-dev", "libsqlite3-dev",
)
THREAD_COUNTS = (1, 4)
REPEATS = 7
COMMAND_TIMEOUT_SECONDS = 900
WORKLOADS = {
    "pair": 200_000,
    "churn": 200_000,
    "request-cache": 50_000,
    "route-index": 20_000,
    "fragmentation": 20_000,
}
RATE_KEYS = {
    "pair": "allocation_free_pairs_per_second",
    "churn": "live_set_rotations_per_second",
    "request-cache": "requests_per_second",
    "route-index": "requests_per_second",
    "sqlite": "requests_per_second",
    "fragmentation": "fragmentation_probes_per_second",
}


def _median_run_metric(runs: list[dict[str, Any]], group: str, key: str) -> float | None:
    values = [run[group][key] for run in runs
              if isinstance(run.get(group), dict) and isinstance(run[group].get(key), (int, float))]
    return statistics.median(values) if values else None


def summarize_rates(rates: list[float]) -> dict[str, float]:
    if not rates or any(not math.isfinite(value) or value <= 0 for value in rates):
        raise ValueError("throughput samples must be finite and positive")
    mean = statistics.fmean(rates)
    return {
        "sample_count": len(rates),
        "median_per_second": statistics.median(rates),
        "minimum_per_second": min(rates),
        "maximum_per_second": max(rates),
        "max_over_min": max(rates) / min(rates),
        "coefficient_of_variation": statistics.pstdev(rates) / mean if mean else 0.0,
    }


def validate_result(result: dict[str, Any], workload: str, allocators: list[str],
                    iterations: int, threads: int, repeats: int) -> None:
    operation = result.get("workload", {})
    expected_operations = iterations * threads
    expected_operation_name = {
        "pair": "allocate-write-free",
        "churn": "live-set-churn",
        "request-cache": "request-cache-insert-lookup-update-evict",
        "route-index": "route-config-index-build-lookup-update",
        "sqlite": "sqlite-memory-insert-select-update-delete",
        "fragmentation": "alternating-medium-span-holes",
    }[workload]
    if (operation.get("operation") != expected_operation_name or
            operation.get("iterations") != iterations or
            operation.get("threads") != threads or
            operation.get("repeats") != repeats or
            operation.get("total_operations_per_run") != expected_operations):
        raise ValueError(f"{workload}: top-level workload counts do not match the requested run")
    if workload == "sqlite" and (operation.get("database_engine") != "SQLite" or
                                  operation.get("database_mode") != "in-memory"):
        raise ValueError("sqlite: database workload metadata is missing or invalid")

    results = result.get("results")
    if not isinstance(results, list) or [item.get("allocator") for item in results] != allocators:
        raise ValueError(f"{workload}: allocator results do not match the requested backend list")

    logical_signatures: set[tuple[int, int, int, int, int]] = set()
    for allocator_result in results:
        expected_profile = {
            "memguard": "performance",
            "memguard_thread_cache": "performance",
            "memguard_balanced": "balanced",
        }.get(allocator_result.get("allocator"))
        if allocator_result.get("protection_profile") != expected_profile:
            raise ValueError(f"{workload}: incorrect protection profile for {allocator_result.get('allocator')}")
        runs = allocator_result.get("runs")
        if not isinstance(runs, list) or len(runs) != repeats:
            raise ValueError(f"{workload}: {allocator_result.get('allocator')} returned the wrong repeat count")
        for run in runs:
            if run.get("elapsed_ns", 0) <= 0 or run.get(RATE_KEYS[workload], 0) <= 0:
                raise ValueError(f"{workload}: missing positive elapsed time or throughput")
            if workload != "fragmentation" and "allocator_native_stats_at_staged_holes" in run:
                raise ValueError("native allocator stats present outside fragmentation workload")
            if workload in ("request-cache", "route-index", "sqlite", "fragmentation"):
                signature = (
                    run.get("request_count", -1), run.get("allocation_count", -1),
                    run.get("eviction_count", -1), run.get("update_count", -1), run.get("checksum", -1),
                )
                if signature[0] != expected_operations or signature[1] <= 0:
                    raise ValueError(f"{workload}: invalid logical counts for {allocator_result['allocator']}")
                logical_signatures.add(signature)
    if workload in ("request-cache", "route-index", "sqlite", "fragmentation") and len(logical_signatures) != 1:
        raise ValueError(f"{workload} logical results differ across allocators or repeats")
    if workload == "fragmentation":
        for allocator_result in results:
            for run in allocator_result["runs"]:
                stats = run.get("allocator_fragmentation_at_staged_holes")
                if allocator_result["allocator"] in MEMGUARD_ALLOCATORS:
                    if (not isinstance(stats, dict) or stats.get("live_allocations") != 256 or
                            stats.get("live_bytes", 0) <= 0 or stats.get("span_fragmented_free_bytes", 0) <= 0):
                        raise ValueError("fragmentation: memguard staged span counters are missing or empty")
                elif stats is not None:
                    raise ValueError("fragmentation: backend without allocator counters must report null")
                native = run.get("allocator_native_stats_at_staged_holes")
                allocator_name = allocator_result["allocator"]
                if native is not None:
                    expected_backend = allocator_name if allocator_name in ("mimalloc", "jemalloc") else None
                    if (workload != "fragmentation" or not isinstance(native, dict) or
                            expected_backend is None or native.get("backend") != expected_backend):
                        raise ValueError("fragmentation: invalid native allocator stats backend")
                    fields = {
                        "mimalloc": ("malloc_normal_current_bytes", "malloc_huge_current_bytes",
                                     "reserved_current_bytes", "committed_current_bytes"),
                        "jemalloc": ("stats_allocated_bytes", "stats_active_bytes", "stats_resident_bytes",
                                     "stats_mapped_bytes", "stats_retained_bytes"),
                    }[expected_backend]
                    if set(native) - (set(fields) | {"backend"}):
                        raise ValueError("fragmentation: unexpected native allocator stats field")
                    for field in fields:
                        value = native.get(field)
                        if value is not None and (not isinstance(value, int) or isinstance(value, bool) or value < 0):
                            raise ValueError("fragmentation: invalid native allocator stats value")
                    if not any(native.get(field) is not None for field in fields):
                        raise ValueError("fragmentation: native allocator stats have no available values")
                capacity = run.get("payload_capacity_slack_sample")
                if capacity is not None:
                    if not isinstance(capacity, dict):
                        raise ValueError("fragmentation: invalid payload-capacity slack sample")
                    requested = capacity.get("requested_bytes", 0)
                    usable = capacity.get("usable_payload_bytes", 0)
                    if (capacity.get("allocation_count") != 512 or
                            requested <= 0 or usable < requested or
                            capacity.get("payload_capacity_slack_bytes") != usable - requested):
                        raise ValueError("fragmentation: invalid payload-capacity slack sample")


def _run(command: list[str], timeout_seconds: int = COMMAND_TIMEOUT_SECONDS) -> subprocess.CompletedProcess[str]:
    process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               text=True, start_new_session=(os.name == "posix"))
    try:
        stdout, stderr = process.communicate(timeout=timeout_seconds)
    except subprocess.TimeoutExpired:
        if os.name == "posix":
            os.killpg(process.pid, signal.SIGTERM)
            try:
                stdout, stderr = process.communicate(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                stdout, stderr = process.communicate()
        else:
            try:
                subprocess.run(
                    ["taskkill", "/PID", str(process.pid), "/T", "/F"],
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    text=True, timeout=10, check=False,
                )
            except (OSError, subprocess.TimeoutExpired):
                process.kill()
            try:
                stdout, stderr = process.communicate(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                stdout, stderr = process.communicate()
        raise TimeoutError(f"command exceeded {timeout_seconds}s: {Path(command[0]).name}\n{stderr[-4000:]}")
    return subprocess.CompletedProcess(command, process.returncode, stdout, stderr)


def _capture(command: list[str], timeout: int = 20) -> str | None:
    executable = shutil.which(command[0])
    if executable is None:
        return None
    result = _run([executable, *command[1:]], timeout)
    return result.stdout.strip() if result.returncode == 0 else None


def _version(package: str) -> str | None:
    output = _capture(["dpkg-query", "-W", "-f=${Version}", package])
    return output or None


def package_inventory(versions: dict[str, str | None]) -> tuple[dict[str, str], list[str]]:
    installed = {name: version for name, version in versions.items() if version is not None}
    absent = sorted(name for name, version in versions.items() if version is None)
    return installed, absent


def _cmake_cache_values(cli: Path) -> dict[str, str]:
    desired = {
        "CMAKE_BUILD_TYPE",
        "CMAKE_CXX_COMPILER",
        "CMAKE_CXX_COMPILER_ID",
        "CMAKE_CXX_COMPILER_VERSION",
    }
    candidates = (cli.parent / "CMakeCache.txt", cli.parent.parent / "CMakeCache.txt")
    cache = next((path for path in candidates if path.is_file()), None)
    if cache is None:
        return {}
    values: dict[str, str] = {}
    for line in cache.read_text(errors="replace").splitlines():
        if line.startswith("//") or not line or "=" not in line or ":" not in line.partition("=")[0]:
            continue
        key, _, value = line.partition("=")
        name, _, _kind = key.partition(":")
        if name in desired:
            values[name] = value
    compiler_files = sorted((cache.parent / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake"))
    if compiler_files:
        compiler_text = compiler_files[-1].read_text(errors="replace")
        for name in ("CMAKE_CXX_COMPILER_ID", "CMAKE_CXX_COMPILER_VERSION", "CMAKE_CXX_COMPILER"):
            if name in values:
                continue
            match = re.search(rf'^set\({name}\s+"([^"]*)"\)', compiler_text, re.MULTILINE)
            if match:
                values[name] = match.group(1)
    return values


def collect_metadata(cli: Path, allocators: list[str], scudo_loaded: bool,
                     build_configuration: str | None = None) -> dict[str, Any]:
    cpu_model = None
    if platform.system() == "Linux":
        try:
            for line in Path("/proc/cpuinfo").read_text(errors="replace").splitlines():
                if line.lower().startswith("model name"):
                    cpu_model = line.split(":", 1)[-1].strip()
                    break
        except OSError:
            pass
    cpu_model = cpu_model or platform.processor() or None
    distro = ""
    if platform.system() == "Linux":
        try:
            distro = Path("/etc/os-release").read_text(errors="replace")
        except OSError:
            pass
    cmake_cache = _cmake_cache_values(cli)
    packages, packages_not_installed = package_inventory(
        {name: _version(name) for name in PACKAGE_NAMES}
        if platform.system() == "Linux" else {})
    compiler_id = cmake_cache.get("CMAKE_CXX_COMPILER_ID")
    compiler_version = cmake_cache.get("CMAKE_CXX_COMPILER_VERSION")
    compiler_path = cmake_cache.get("CMAKE_CXX_COMPILER")
    return {
        "study_schema_version": 1,
        "created_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "platform": platform.platform(),
        "kernel": platform.release(),
        "distribution": next((line.partition("=")[2].strip('"') for line in distro.splitlines()
                               if line.startswith("PRETTY_NAME=")), None),
        "cpu_model": cpu_model,
        "machine": platform.machine(),
        "logical_processors": os.cpu_count(),
        "git_revision": os.environ.get("GITHUB_SHA", "local"),
        "github_runner_image": os.environ.get("ImageOS"),
        "github_runner_image_version": os.environ.get("ImageVersion"),
        "build_configuration": build_configuration or cmake_cache.get("CMAKE_BUILD_TYPE"),
        "toolchain": {
            "compiler_id": compiler_id,
            "compiler_version": compiler_version,
            "compiler_path": compiler_path,
            "compiler": _capture(["c++", "--version"]) if platform.system() == "Linux" else None,
            "cmake": _capture(["cmake", "--version"]),
            "glibc": _capture(["ldd", "--version"]) if platform.system() == "Linux" else None,
        },
        "packages": packages,
        "packages_not_installed": packages_not_installed,
        "available_allocators": allocators,
        "scudo_runtime_loaded": scudo_loaded,
        "benchmark_cli": str(cli.name),
        "timing_note": "Informational measurements from the recorded host; no timing threshold is applied.",
    }


def _write_summary(output_dir: Path, scenarios: list[dict[str, Any]], system: str) -> None:
    summary_rows = []
    for scenario in scenarios:
        scenario_rows = []
        for allocator in scenario["result"]["results"]:
            rates = [float(run[RATE_KEYS[scenario["workload"]]]) for run in allocator["runs"]]
            latency = allocator.get("latency_ns", {})
            runs = allocator["runs"]
            payload_capacity_samples = [
                run.get("payload_capacity_slack_sample") for run in runs
                if isinstance(run.get("payload_capacity_slack_sample"), dict)
            ]
            staged_residency_deltas = [
                run["staged_process_residency"]["resident_delta_bytes"] for run in runs
                if isinstance(run.get("staged_process_residency"), dict) and
                isinstance(run["staged_process_residency"].get("resident_delta_bytes"), (int, float))
            ]
            native_fields = {
                "mimalloc": ("malloc_normal_current_bytes", "malloc_huge_current_bytes",
                             "reserved_current_bytes", "committed_current_bytes"),
                "jemalloc": ("stats_allocated_bytes", "stats_active_bytes", "stats_resident_bytes",
                             "stats_mapped_bytes", "stats_retained_bytes"),
            }
            native_stats = {(backend, name): [run.get("allocator_native_stats_at_staged_holes", {}).get(name)
                                   for run in runs
                                   if isinstance(run.get("allocator_native_stats_at_staged_holes"), dict) and
                                   run["allocator_native_stats_at_staged_holes"].get("backend") == backend and
                                   run["allocator_native_stats_at_staged_holes"].get(name) is not None]
                            for backend, names in native_fields.items() for name in names}
            row = {
                "workload": scenario["workload"],
                "threads": scenario["threads"],
                "allocator": allocator["allocator"],
                "protection_profile": allocator.get("protection_profile"),
                "allocator_version": allocator.get("allocator_version"),
                "latency_sample_count": allocator.get("sample_count"),
                "latency_p50_ns": latency.get("p50_ns"),
                "latency_p95_ns": latency.get("p95_ns"),
                "latency_p99_ns": latency.get("p99_ns"),
                "process_peak_rss_bytes_median": _median_run_metric(runs, "process_memory", "peak_rss_bytes"),
                "allocator_reserved_virtual_bytes_median": _median_run_metric(
                    runs, "allocator_memory", "reserved_virtual_bytes_after_run"),
                "allocator_fragmented_free_bytes_median": _median_run_metric(
                    runs, "allocator_memory", "span_fragmented_free_bytes_after_run"),
                "allocator_overhead_and_free_estimate_bytes_median": _median_run_metric(
                    runs, "allocator_memory", "reserved_overhead_and_free_estimate_bytes_after_run"),
                "allocator_fragmentation_stage_live_allocations_median": _median_run_metric(
                    runs, "allocator_fragmentation_at_staged_holes", "live_allocations"),
                "allocator_fragmentation_stage_live_bytes_median": _median_run_metric(
                    runs, "allocator_fragmentation_at_staged_holes", "live_bytes"),
                "allocator_fragmentation_stage_span_free_bytes_median": _median_run_metric(
                    runs, "allocator_fragmentation_at_staged_holes", "span_free_bytes"),
                "allocator_fragmentation_stage_largest_free_range_bytes_median": _median_run_metric(
                    runs, "allocator_fragmentation_at_staged_holes", "span_largest_free_range_bytes"),
                "allocator_fragmentation_stage_fragmented_free_bytes_median": _median_run_metric(
                    runs, "allocator_fragmentation_at_staged_holes", "span_fragmented_free_bytes"),
                "native_allocator_stats_available_repeats": max((len(values) for values in native_stats.values()), default=0),
                **{f"{backend}_{field}_available_repeats": len(native_stats[(backend, field)])
                   for backend, names in native_fields.items() for field in names},
                **{f"{backend}_{field}_median": statistics.median(native_stats[(backend, field)]) if native_stats[(backend, field)] else None
                   for backend, names in native_fields.items() for field in names},
                "staged_process_residency_available_repeats": len(staged_residency_deltas),
                "staged_process_resident_delta_bytes_median": statistics.median(staged_residency_deltas)
                    if staged_residency_deltas else None,
                "payload_capacity_slack_sample_available_repeats": len(payload_capacity_samples),
                "payload_capacity_requested_bytes_median": statistics.median(
                    [sample["requested_bytes"] for sample in payload_capacity_samples]
                ) if payload_capacity_samples else None,
                "payload_capacity_slack_bytes_median": statistics.median(
                    [sample["payload_capacity_slack_bytes"] for sample in payload_capacity_samples]
                ) if payload_capacity_samples else None,
                **summarize_rates(rates),
            }
            scenario_rows.append(row)
        baseline = next((row for row in scenario_rows if row["allocator"] == "system_malloc"), None)
        memguard_baseline = next((row for row in scenario_rows if row["allocator"] == "memguard"), None)
        for row in scenario_rows:
            baseline_rate = baseline["median_per_second"] if baseline else None
            row["system_malloc_median_per_second"] = baseline_rate
            row["throughput_ratio_vs_system_malloc"] = (
                row["median_per_second"] / baseline_rate if baseline_rate else None
            )
            row["throughput_change_percent_vs_system_malloc"] = (
                (row["median_per_second"] / baseline_rate - 1.0) * 100.0
                if baseline_rate else None
            )
            cache_comparison = (
                row["allocator"] in MEMGUARD_CACHE_ALLOCATORS and memguard_baseline is not None
            )
            row["memguard_uncached_median_per_second"] = (
                memguard_baseline["median_per_second"] if memguard_baseline else None
            )
            row["throughput_ratio_vs_memguard_uncached"] = (
                row["median_per_second"] / memguard_baseline["median_per_second"]
                if cache_comparison else None
            )
            row["throughput_change_percent_vs_memguard_uncached"] = (
                (row["median_per_second"] / memguard_baseline["median_per_second"] - 1.0) * 100.0
                if cache_comparison else None
            )
            summary_rows.append(row)
    payload = {
        "summary_schema_version": 1,
        "interpretation": "Dispersion describes repeat variability; it is not a pass/fail rule or a performance claim.",
        "rows": summary_rows,
    }
    (output_dir / "summary.json").write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    lines = [
        f"# Native {system} allocator benchmark study", "",
        "Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.",
        "All scenarios used the same iteration count and deterministic workload for every allocator.", "",
        "| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Staged process RSS Δ (MiB) | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Native stats (backend-specific bytes; repeats) | Max/min | CV |",
        "|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|---:|",
    ]
    for row in summary_rows:
        ratio = row["throughput_ratio_vs_system_malloc"]
        ratio_display = f"{ratio:.2f}x" if ratio is not None else "n/a"
        cache_ratio = row["throughput_ratio_vs_memguard_uncached"]
        cache_ratio_display = f"{cache_ratio:.2f}x" if cache_ratio is not None else "n/a"
        latencies = [row[f"latency_p{percentile}_ns"] for percentile in (50, 95, 99)]
        latency_display = " / ".join(str(value) if value is not None else "n/a" for value in latencies)
        memory_display = lambda key: f"{row[key] / (1024 * 1024):.2f}" if row[key] is not None else "n/a"
        capacity_slack_display = (str(int(row["payload_capacity_slack_bytes_median"]))
                                  if row["payload_capacity_slack_bytes_median"] is not None else "n/a")
        native_display = "; ".join(
            f"{key}={int(row[key]) if row[key] is not None else 'n/a'} ({row[key.replace('_median', '_available_repeats')]} repeats)"
            for key in row if key.endswith("_bytes_median") and key.startswith(("mimalloc_", "jemalloc_"))
        ) or "n/a"
        lines.append(
            f"| {row['workload']} | {row['threads']} | {row['allocator']} | {row['protection_profile'] or 'n/a'} | {row['median_per_second']:.2f} | "
            f"{ratio_display} | {cache_ratio_display} | {latency_display} | {memory_display('process_peak_rss_bytes_median')} | "
            f"{memory_display('staged_process_resident_delta_bytes_median')} | "
            f"{memory_display('allocator_reserved_virtual_bytes_median')} | "
            f"{memory_display('allocator_fragmented_free_bytes_median')} | "
            f"{memory_display('allocator_fragmentation_stage_fragmented_free_bytes_median')} | "
            f"{memory_display('allocator_fragmentation_stage_largest_free_range_bytes_median')} | "
            f"{capacity_slack_display} | {native_display} | "
            f"{row['max_over_min']:.2f}x | "
            f"{row['coefficient_of_variation']:.3f} |"
        )
    lines.extend(["", "`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.",
                  "Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.",
                  "These measurements do not establish DESIGN.md performance targets or general allocator rankings.", ""])
    lines.append("Staged process RSS delta is whole-process resident memory after 512 varied allocations are staged and half are released, minus the resident baseline before staging. It includes runtime, library, allocator metadata, and resident pages; it is not an allocator-internal fragmentation counter.")
    (output_dir / "summary.md").write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--scudo-library", type=Path)
    parser.add_argument("--allocators", nargs="+",
                        help="allocator IDs to compare (defaults to the Linux study set or Windows baseline set)")
    parser.add_argument("--include-sqlite", action="store_true",
                        help="run the optional SQLite workload (requires a Linux CLI built with MEMGUARD_BENCH_ENABLE_SQLITE)")
    parser.add_argument("--build-configuration")
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    output_dir = args.output_dir.resolve()
    if output_dir.exists() and any(output_dir.iterdir()):
        parser.error("output directory must be empty")
    raw_dir = output_dir / "raw"
    raw_dir.mkdir(parents=True, exist_ok=True)

    availability = _run([str(cli), "benchmark", "--list-allocators"], 30)
    if availability.returncode != 0:
        raise RuntimeError(f"could not list benchmark backends: {availability.stderr[-4000:]}")
    available_direct = {
        line.split("\t", 1)[0] for line in availability.stdout.splitlines()
        if "\tavailable\t" in line
    }
    default_allocators = LINUX_ALLOCATORS if platform.system() == "Linux" else WINDOWS_ALLOCATORS
    allocators = args.allocators or list(default_allocators)
    if len(set(allocators)) != len(allocators):
        raise RuntimeError("allocator IDs must not be repeated")
    missing = [name for name in allocators if name not in available_direct]
    if missing:
        raise RuntimeError(f"requested allocator adapters are unavailable: {', '.join(missing)}")

    scudo_loaded = False
    if args.scudo_library is not None:
        if platform.system() != "Linux":
            raise RuntimeError("Scudo runtime mapping is supported only by the Linux benchmark")
        library = args.scudo_library.resolve(strict=True)
        if not library.is_file():
            raise RuntimeError("Scudo path must name a regular shared runtime")
        if "scudo" not in allocators:
            allocators.append("scudo")

    scenarios: list[dict[str, Any]] = []
    workloads = dict(WORKLOADS)
    if args.include_sqlite:
        if platform.system() != "Linux":
            raise RuntimeError("the SQLite workload is supported only by the Linux benchmark build")
        workloads["sqlite"] = 10_000
    total_commands = sum(1 if workload in ("fragmentation", "sqlite") else len(THREAD_COUNTS)
                         for workload in workloads)
    for workload, iterations in workloads.items():
        for threads in ((1,) if workload in ("fragmentation", "sqlite") else THREAD_COUNTS):
            command = [str(cli), "benchmark", "--iterations", str(iterations),
                       "--repeats", str(REPEATS), "--threads", str(threads),
                       "--workload", workload]
            for allocator in allocators:
                command.extend(["--allocator", allocator])
            if args.scudo_library is not None:
                command.extend(["--allocator-library", f"scudo={library}"])
            print(f"[{len(scenarios) + 1}/{total_commands}] {workload}, {threads} workers, "
                  f"{len(allocators)} allocators x {REPEATS} repeats", flush=True)
            result = _run(command, COMMAND_TIMEOUT_SECONDS)
            if result.returncode != 0:
                raise RuntimeError(f"benchmark failed ({workload}, {threads} workers): {result.stderr[-6000:]}")
            try:
                payload = json.loads(result.stdout)
                validate_result(payload, workload, allocators, iterations, threads, REPEATS)
            except (json.JSONDecodeError, ValueError, KeyError, TypeError) as error:
                raise RuntimeError(f"invalid benchmark result ({workload}, {threads} workers): {error}") from error
            if "scudo" in allocators:
                scudo_loaded = True
            filename = f"{workload.replace('-', '_')}-workers-{threads}.json"
            (raw_dir / filename).write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
            scenarios.append({"workload": workload, "threads": threads, "result": payload})

    metadata = collect_metadata(cli, allocators, scudo_loaded, args.build_configuration)
    (output_dir / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    _write_summary(output_dir, scenarios, platform.system())
    print(f"Study complete. Results saved to {output_dir}", flush=True)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, TimeoutError) as error:
        print(f"benchmark study: {error}", file=sys.stderr)
        raise SystemExit(1)
