# Allocator-Native Memory Snapshots Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** Capture and publish optional allocator-native memory snapshots during the staged-hole benchmark without conflating backend-specific counters.

**Architecture:** Add a backend-tagged fixed-width native snapshot separate from Memguard's `AllocatorMemoryStats`. Each backend has named JSON metrics and per-field availability. Optional adapters query native APIs outside the timed benchmark section; unsupported counters remain unavailable. The Python study runner validates and summarizes each named metric independently without cross-backend aggregation.

**Tech Stack:** C++20, CMake/CTest, optional mimalloc/jemalloc APIs, Python unittest benchmark tooling.

**Spec:** [Allocator-native memory snapshot design](../specs/2026-12-10-allocator-native-memory-snapshots-design.md)

## Global Constraints

- Keep optional allocator packages optional and local; do not fetch dependencies.
- Keep process RSS, Memguard span counters, per-allocation usable slack, and native allocator snapshots distinct.
- Unsupported or stats-disabled backends serialize unavailable fields as `null`.
- Do not claim cross-allocator metric equivalence.
- macOS work remains deferred.

## Review Focus

- Stats APIs missing at runtime must leave the allocator adapter operational and emit null metrics; test absent-symbol behavior.
- Jemalloc stats freshness must use the epoch control before reads; test epoch/control failure leaves counters unavailable.
- Mimalloc v3 snapshots use the benchmark thread heap getter; older versions or unavailable runtime symbols serialize null metrics.
- The new result fields must remain bounded and preserve worker protocol validation; test malformed availability/value combinations.
- Summary aggregation must omit unavailable samples and report repeat counts so partial availability is visible.

---

### Task 1: Extend the worker snapshot schema

**Files:** `src/benchmark/allocator_backend.hpp`, `src/benchmark/worker.hpp`, `src/benchmark/worker.cpp`, `src/cli/main.cpp`, `tests/benchmark/worker_protocol_test.cpp`, `tests/cli/benchmark_schema.cmake`

**Interfaces:** Add a trivially copyable `AllocatorNativeStats` with an explicit backend tag, per-field availability mask, and fixed-width value slots. Mimalloc v3 fields are `malloc_normal_current_bytes`, `malloc_huge_current_bytes`, `reserved_current_bytes`, and `committed_current_bytes`; jemalloc fields are `stats_allocated_bytes`, `stats_active_bytes`, `stats_resident_bytes`, `stats_mapped_bytes`, and `stats_retained_bytes`. Add an optional `AllocatorAdapter::native_snapshot` and `allocator_native_stats_at_staged_holes` to `BenchmarkWorkerRecord`. No common semantic name may be assigned to backend-specific values.

- [x] Add worker protocol tests that Memguard returns no native backend snapshot, a fake/test adapter returns exact values, unavailable metrics remain null, and non-fragmentation requests carry no staged native snapshot.
- [x] Run the targeted worker protocol and CLI schema tests and observe expected failures.
- [x] Implement fixed-width stats and availability flags; keep the wire record trivially copyable and bump `kBenchmarkProtocolVersion`.
- [x] Sample native counters after staging and freeing alternating blocks, before timed probes, and serialize per-run plus median-run fields.
- [x] Run focused worker/CLI tests and full Windows Debug CTest.

### Task 2: Add optional mimalloc and jemalloc native queries

**Files:** `src/benchmark/optional_backends.cpp`, `tests/benchmark/optional_backend_test.cpp`

- [x] Add adapter tests for native stats API availability and per-field masks; Linux CI exercises installed optional allocator adapters. Mimalloc older-version fallback is explicitly unavailable.
- [x] Implement Mimalloc v3 `mi_theap_stats_get` using matching headers, validate structure size/version, and report documented normal/huge current allocation bytes, reserved bytes, and committed bytes. Older versions or missing runtime symbols leave metrics unavailable without affecting allocation.
- [x] Implement jemalloc epoch refresh plus reads for allocated, active, resident, mapped, and retained counters; missing controls or stats-disabled builds return unavailable without failing allocator initialization.
- [x] Ubuntu 24.04 Docker build with mimalloc and jemalloc installed passed; worker protocol, optional backend, and CLI schema tests passed 3/3; a real fragmentation run emitted all five jemalloc metrics while older system mimalloc returned null. Windows dependency-free Debug CTest passed 65/65.

### Task 3: Validate and summarize native staged metrics

**Files:** `scripts/run_benchmark_study.py`, `tests/scripts/test_benchmark_study.py`, benchmark evidence docs.

- [x] Add failing tests proving named allocator-native metrics are validated only when marked available, summarized with repeat counts, and absent metrics remain null.
- [x] Implement per-metric median aggregation and Markdown columns with names that preserve backend-specific semantics.
- [x] Update the benchmark report methodology and DESIGN/release-gate coverage to distinguish native allocator snapshots from process RSS, Memguard span counters, and payload slack.
- [x] Run Python script tests (21/21), local Windows Debug CTest (65/65), and Ubuntu 24.04 Docker Linux worker/optional-adapter/CLI schema tests (3/3) with mimalloc and jemalloc packages installed. A real one-repeat fragmentation smoke run reports all five jemalloc fields; Ubuntu packaged mimalloc is older than v3 and correctly returns null. Seven-repeat report publication is not required for this instrumentation change; the broader benchmark and allocator-policy gates remain open. Hosted Linux/Windows x64/ARM64 PR CI and CodeQL passed on PR #10.

### Task 4: Review and land

- [x] Review the complete diff for metric naming, optional API failure behavior, protocol consistency, and privacy/path leakage.
- [x] Run `git diff --check`, Python script tests, full local Windows Debug CTest, and focused optional-backend Linux CTest. Hosted Linux/Windows x64/ARM64 matrix and CodeQL passed for PR #10; merge-triggered main runs 48654567308 and 48654567024 were pending at the time of this update.
- [x] Commit the implementation and evidence update in `1d1e1f1` (PR #10).
