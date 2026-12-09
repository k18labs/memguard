#!/usr/bin/env python3
"""Compare adjacent allocator revisions on one host and retain every raw run."""
from __future__ import annotations

import argparse
import json
import math
import os
import platform
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

ALLOCATORS = ("system_malloc", "memguard")
WORKLOADS = {
    "pair": ("allocation_free_pairs_per_second", 200_000),
    "churn": ("live_set_rotations_per_second", 200_000),
    "request-cache": ("requests_per_second", 50_000),
}


def summarize_rates(rates: list[float]) -> dict[str, float | int]:
    if not rates or any(not math.isfinite(rate) or rate <= 0 for rate in rates):
        raise ValueError("throughput samples must be finite and positive")
    return {
        "sample_count": len(rates),
        "median_per_second": statistics.median(rates),
        "minimum_per_second": min(rates),
        "maximum_per_second": max(rates),
    }


def validate_comparison_pair(before: dict[str, Any], after: dict[str, Any]) -> None:
    before_workload = before.get("workload")
    after_workload = after.get("workload")
    if not isinstance(before_workload, dict) or before_workload != after_workload:
        raise ValueError("workload inputs differ between revisions")
    if before_workload.get("repeats") != 1:
        raise ValueError("each comparison command must contain exactly one repeat")

    def allocator_runs(data: dict[str, Any]) -> dict[str, dict[str, Any]]:
        results = data.get("results")
        if not isinstance(results, list) or [item.get("allocator") for item in results] != list(ALLOCATORS):
            raise ValueError("comparison must contain system_malloc and memguard in a fixed order")
        mapped: dict[str, dict[str, Any]] = {}
        for item in results:
            runs = item.get("runs")
            if not isinstance(runs, list) or len(runs) != 1:
                raise ValueError("each allocator result must contain exactly one run")
            run = runs[0]
            if run.get("elapsed_ns", item.get("elapsed_ns", 0)) <= 0:
                raise ValueError("benchmark elapsed time must be positive")
            mapped[item["allocator"]] = run
        return mapped

    before_runs = allocator_runs(before)
    after_runs = allocator_runs(after)
    if before_workload.get("operation") == "request-cache-insert-lookup-update-evict":
        signature_keys = ("request_count", "allocation_count", "eviction_count", "update_count", "checksum")
        signatures = []
        for runs in (before_runs, after_runs):
            signatures.append({name: tuple(runs[name].get(key) for key in signature_keys)
                               for name in ALLOCATORS})
        if (signatures[0]["system_malloc"] != signatures[0]["memguard"] or
                signatures[1]["system_malloc"] != signatures[1]["memguard"] or
                signatures[0]["system_malloc"] != signatures[1]["system_malloc"]):
            raise ValueError("request-cache logical counts or checksums differ")


def _rate(result: dict[str, Any], key: str) -> float:
    value = result.get(key)
    if not isinstance(value, (int, float)) or not math.isfinite(value) or value <= 0:
        raise ValueError(f"benchmark result is missing positive {key}")
    return float(value)


def _metadata(args: argparse.Namespace) -> dict[str, Any]:
    return {
        "created_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "host": {
            "os": platform.platform(),
            "cpu": platform.processor() or None,
            "logical_processors": os.cpu_count(),
            "machine": platform.machine(),
        },
        "python": platform.python_version(),
        "cmake": _version(["cmake", "--version"]),
        "compiler": args.compiler_description,
        "build_configuration": args.build_configuration,
        "before_commit": args.before_commit,
        "after_commit": args.after_commit,
        "iterations_per_worker": {workload: WORKLOADS[workload][1] for workload in WORKLOADS},
        "worker_counts": args.worker_counts,
        "repeats": args.repeats,
        "revision_order": "alternates before/after first across repeats",
    }


def _version(command: list[str]) -> str | None:
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=10, check=True)
    except (OSError, subprocess.SubprocessError):
        return None
    return result.stdout.splitlines()[0] if result.stdout else None


def run_comparison(args: argparse.Namespace) -> dict[str, Any]:
    output = args.output_dir
    output.mkdir(parents=True, exist_ok=True)
    rows: list[dict[str, Any]] = []
    all_runs: dict[tuple[str, int, int, str, str], dict[str, Any]] = {}
    cli_by_revision = {"before": args.before_cli, "after": args.after_cli}
    sha_by_revision = {"before": args.before_commit, "after": args.after_commit}

    for workload, (rate_key, default_iterations) in WORKLOADS.items():
        iterations = getattr(args, f"iterations_{workload.replace('-', '_')}") or default_iterations
        for workers in args.worker_counts:
            for repeat in range(1, args.repeats + 1):
                order = ("before", "after") if repeat % 2 else ("after", "before")
                for revision in order:
                    command = [str(cli_by_revision[revision]), "benchmark", "--workload", workload,
                               "--iterations", str(iterations), "--repeats", "1", "--threads", str(workers)]
                    for allocator in ALLOCATORS:
                        command.extend(("--allocator", allocator))
                    result = subprocess.run(command, capture_output=True, text=True,
                                             timeout=args.timeout_seconds, check=True)
                    try:
                        data = json.loads(result.stdout)
                    except json.JSONDecodeError as error:
                        raise ValueError(f"{revision} {workload} returned invalid JSON") from error
                    raw_path = output / "raw" / f"{workload}-workers-{workers}-{repeat:02}-{revision}.json"
                    raw_path.parent.mkdir(parents=True, exist_ok=True)
                    raw_path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
                    operation = data.get("workload", {})
                    if (operation.get("iterations") != iterations or operation.get("threads") != workers or
                            operation.get("total_operations_per_run") != iterations * workers or
                            operation.get("repeats") != 1):
                        raise ValueError(f"{revision} {workload} returned unexpected workload settings")
                    validate_comparison_pair(data, data)
                    for allocator_result in data["results"]:
                        allocator = allocator_result.get("allocator")
                        if allocator not in ALLOCATORS:
                            raise ValueError(f"{revision} {workload} returned unexpected allocator {allocator}")
                        rate = _rate(allocator_result, rate_key)
                        run = allocator_result.get("runs", [{}])[0]
                        rows.append({
                            "workload": workload, "threads": workers, "repeat": repeat,
                            "revision": revision, "commit": sha_by_revision[revision],
                            "allocator": allocator, "operations_per_second": rate,
                            "elapsed_ns": run.get("elapsed_ns", allocator_result.get("elapsed_ns")),
                            "raw_file": str(Path("raw") / raw_path.name),
                        })
                        all_runs[(workload, workers, repeat, revision, allocator)] = data
                validate_comparison_pair(
                    all_runs[(workload, workers, repeat, "before", "system_malloc")],
                    all_runs[(workload, workers, repeat, "after", "system_malloc")],
                )

    summary_rows = []
    for workload in WORKLOADS:
        for workers in args.worker_counts:
            for allocator in ALLOCATORS:
                rates_by_revision = {
                    revision: [row["operations_per_second"] for row in rows
                               if row["workload"] == workload and row["threads"] == workers and
                               row["allocator"] == allocator and row["revision"] == revision]
                    for revision in ("before", "after")
                }
                before_stats = summarize_rates(rates_by_revision["before"])
                after_stats = summarize_rates(rates_by_revision["after"])
                summary_rows.append({
                    "workload": workload, "threads": workers, "allocator": allocator,
                    "before": before_stats, "after": after_stats,
                    "change_percent": (after_stats["median_per_second"] /
                                       before_stats["median_per_second"] - 1.0) * 100.0,
                })
    payload = {"schema_version": 1, "metadata": _metadata(args),
               "rows": summary_rows, "raw_runs": rows}
    (output / "summary.json").write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    _write_markdown(output / "summary.md", payload)
    return payload


def _write_markdown(path: Path, payload: dict[str, Any]) -> None:
    metadata = payload["metadata"]
    lines = [
        "# Same-host allocator counter comparison", "",
        f"Before `{metadata['before_commit']}`; after `{metadata['after_commit']}`.",
        f"Host: {metadata['host']['os']}; CPU: {metadata['host']['cpu'] or 'unknown'}; "
        f"logical processors: {metadata['host']['logical_processors']}.",
        f"Compiler: {metadata['compiler'] or 'runner default'}; build: {metadata['build_configuration']}.",
        f"Repeats: {metadata['repeats']}; alternating revision order; worker counts: {', '.join(map(str, metadata['worker_counts']))}.", "",
        "| Workload | Workers | Allocator | Before median ops/s | After median ops/s | Change | Before min–max | After min–max |",
        "|---|---:|---|---:|---:|---:|---:|---:|",
    ]
    for row in payload["rows"]:
        before, after = row["before"], row["after"]
        lines.append(
            f"| {row['workload']} | {row['threads']} | {row['allocator']} | "
            f"{before['median_per_second']:.2f} | {after['median_per_second']:.2f} | "
            f"{row['change_percent']:+.1f}% | {before['minimum_per_second']:.2f}–{before['maximum_per_second']:.2f} | "
            f"{after['minimum_per_second']:.2f}–{after['maximum_per_second']:.2f} |"
        )
    lines.extend(["", "Each raw one-repeat command is retained under `raw/`. Timing results are informational; they have no pass/fail threshold.",
                  "The request-cache checksums and logical counts must match across allocators and revisions.", ""])
    path.write_text("\n".join(lines), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before-cli", type=Path, required=True)
    parser.add_argument("--after-cli", type=Path, required=True)
    parser.add_argument("--before-commit", required=True)
    parser.add_argument("--after-commit", required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--build-configuration", default="Release")
    parser.add_argument("--compiler-description")
    parser.add_argument("--repeats", type=int, default=7)
    parser.add_argument("--worker-counts", type=int, nargs="+", default=[1, 4])
    parser.add_argument("--iterations-pair", type=int)
    parser.add_argument("--iterations-churn", type=int)
    parser.add_argument("--iterations-request-cache", type=int)
    parser.add_argument("--timeout-seconds", type=int, default=900)
    args = parser.parse_args(argv)
    for name in ("before_cli", "after_cli"):
        path = getattr(args, name)
        if not path.is_file():
            parser.error(f"{name.replace('_', '-')} does not exist: {path}")
        setattr(args, name, path.resolve())
    if args.repeats < 1 or not args.worker_counts or any(count < 1 for count in args.worker_counts):
        parser.error("repeats and worker counts must be positive")
    try:
        run_comparison(args)
    except (OSError, subprocess.SubprocessError, ValueError, KeyError, IndexError, TypeError) as error:
        print(f"counter comparison failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
