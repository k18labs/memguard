# Memguard Benchmark Comparisons Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. All implementation checklist items are complete.

**Goal:** Extend `memguard benchmark` with deterministic application-style workloads and optional, process-isolated allocator comparisons while preserving the current dependency-free system/memguard behavior.

**Status:** Original implementation checklist complete on `main` at `c5a722d`. Task 5 adds staged process-residency evidence and has passed native Linux/Windows CI and benchmark runs; results are published in the benchmark evidence index.

**Architecture:** Move benchmark execution behind a small adapter and worker boundary. The CLI parent launches one bounded child per allocator/workload/repeat, captures a fixed-size result record, and aggregates JSON; Linux replacement allocators are injected only into their worker child. Optional named-API allocators are detected locally and linked to the CLI only.

**Tech Stack:** C++20, CMake/CTest, platform process APIs (`posix_spawn` on Linux and `CreateProcessW` on Windows), C++ PMR, optional mimalloc/jemalloc, Linux `LD_PRELOAD` replacement libraries.

**Spec:** [2026-12-09-memguard-benchmark-comparisons-design.md](../specs/2026-12-09-memguard-benchmark-comparisons-design.md)

## Global Constraints

- Preserve the current `pair` and `churn` default comparison and additive JSON compatibility.
- System and memguard backends build and run without optional allocator packages.
- Keep allocator dependencies out of `memguard_core` and `memguard_shared`.
- Use the existing limits: iterations 1–1,000,000; repeats 1–25; threads 1–64; latency samples at most 1,024 per worker run.
- Keep benchmark result JSON at or below 1 MiB; optional allocator paths must not appear in output.
- Run each allocator/workload/repeat in an isolated child process. Replacement libraries affect only the Linux child that requested them.
- Use identical operation traces, size distributions, deterministic seeds, warm-up rules, and output fields across backends where the interface supports them.
- Report process RSS separately from allocator-owned statistics; unavailable values are `null`, not zero.
- Timing is informational. CI checks correctness and schema, never timing thresholds.
- Native implementation and support claims remain limited to Linux x86-64 and Windows x86-64. macOS work is deferred; no ARM64 claims.
- Never download dependencies during configure, build, or benchmark execution; users provide optional local packages and paths.

## Review Focus

- Child process startup failure, crash, timeout, truncated or oversized result record must fail clearly without hanging or emitting partial JSON; Task 1 adds protocol/timeout tests.
- An optional backend must not be listed as available unless the target links/loads it; explicitly requesting a missing backend returns an actionable error; Task 2 tests both.
- Every allocation must be freed by the same backend with the same supported alignment contract; Task 2 adds allocation/deallocation pairing and alignment tests.
- The Linux replacement path must be explicit and affect only a child; the child must verify that the requested library loaded; Task 4 tests missing and successful local paths.
- A representative workload must produce identical logical results and operation counts for every backend regardless of thread scheduling; Task 3 asserts the deterministic checksum and counts.
- RSS and allocator-specific statistics must not be conflated; Task 1 and Task 2 verify per-child fields and `null` unavailable values.

---

## File Structure

- `src/cli/main.cpp`: command parsing, hidden worker dispatch, output aggregation.
- `src/benchmark/allocator_backend.hpp/.cpp`: private allocator adapter contract and built-in system/memguard adapters.
- `src/benchmark/worker.hpp/.cpp`: deterministic pair/churn/request-cache execution and fixed worker result record.
- `src/benchmark/process_runner.hpp`, `process_runner_linux.cpp`, `process_runner_windows.cpp`: child startup, bounded IPC, timeout, and optional child-only environment overrides.
- `src/benchmark/optional_backends.cpp`: optional mimalloc and jemalloc adapters, compiled only when detected.
- `src/benchmark/request_cache.cpp`: allocator-aware PMR request-cache workload.
- `CMakeLists.txt`: private source registration, optional package detection, CLI-only links and tests.
- `tests/benchmark/`: adapter, worker protocol, deterministic workload, and backend isolation tests.
- `tests/cli/benchmark_schema.cmake`: preserve current output checks and add new workload/allocator schema cases.
- `README.md`, `docs/design-coverage.md`, `docs/superpowers/plans/2026-12-08-memguard-build.md`: usage, measured coverage, and remaining performance limits.
- `.github/workflows/ci.yml`: default-backend smoke checks and optional-dependency absence coverage.

## Tasks

### Task 1: Isolate benchmark workers and preserve current workloads

**Files:**
- Create: `src/benchmark/allocator_backend.hpp/.cpp`
- Create: `src/benchmark/worker.hpp/.cpp`
- Create: `src/benchmark/process_runner.hpp`
- Create: `src/benchmark/process_runner_linux.cpp`
- Create: `src/benchmark/process_runner_windows.cpp`
- Test: `tests/benchmark/worker_protocol_test.cpp`
- Modify: `src/cli/main.cpp`, `CMakeLists.txt`, `tests/cli/benchmark_schema.cmake`

**Interfaces:**
- `AllocatorMemoryStats` contains an `available` flag and fixed-width counters for peak live requested bytes, live allocations/bytes, quarantine bytes, span free/largest/fragmented bytes, reserved virtual bytes, and reserved overhead estimate.
- `AllocatorAdapter` contains `std::string_view id`, `const char* (*version)() noexcept`, `bool (*initialize)() noexcept`, `void* (*allocate)(std::size_t, std::size_t) noexcept`, `bool (*deallocate)(void*, std::size_t, std::size_t) noexcept`, and `bool (*shutdown)(AllocatorMemoryStats*) noexcept`.
- Built-in registry initially exposes `system_malloc` and `memguard`.
- `BenchmarkWorkerRequest` carries `std::uint32_t protocol_version`, workload and allocator ids, `std::uint64_t iterations`, `threads`, and deterministic seed.
- `BenchmarkWorkerRecord` is fixed-width, versioned, trivially copyable, and carries status, elapsed time, operation count, p50/p95/p99, per-child memory readings with availability flags, and optional memguard allocator statistics.
- `EnvironmentOverride` contains a name/value pair applied only to the child process environment.
- `launch_benchmark_worker(const std::filesystem::path&, const BenchmarkWorkerRequest&, std::chrono::milliseconds, std::span<const EnvironmentOverride>, BenchmarkWorkerRecord*)` starts a worker without a shell, bounds its output, validates the record and exit status, and terminates a timed-out child.

- [x] Add worker-protocol tests for valid records, wrong version/size, truncation, excess output, child failure, and timeout on Linux and Windows.
- [x] Add CLI regression assertions that default `pair` and `churn` JSON retain the current fields and `system_malloc`/`memguard` results.
- [x] Verify the worker tests fail before implementation.
- [x] Move current system/memguard pair and churn execution behind `AllocatorAdapter` and the child worker mode. Use `posix_spawn`/`waitpid` and `CreateProcessW`; do not invoke a shell. Launch one child per backend per repeat.
- [x] Record child-local RSS and optional memguard statistics in each run. Preserve the current top-level host metadata and median summary fields.
- [x] Enforce the 120-second per-worker timeout and existing CLI count limits; never write partial JSON on failure.
- [x] Run focused worker and benchmark CLI tests, then full Debug CTest on Linux and Windows x64; commit.

### Task 2: Add optional mimalloc and jemalloc adapters

**Files:**
- Create: `src/benchmark/optional_backends.cpp`
- Create: `tests/benchmark/optional_backend_test.cpp`
- Create: `tests/benchmark/preload_fixture.c` (Linux-only loader/isolation test library)
- Modify: `src/benchmark/allocator_backend.hpp/.cpp`, `CMakeLists.txt`, `src/cli/main.cpp`

**Interfaces:**
- Extend the registry with optional `mimalloc` and `jemalloc` adapters.
- CLI accepts repeated `--allocator NAME`; omitting it preserves the current default pair `system_malloc,memguard`.
- `memguard benchmark --list-allocators` prints available ids and version/availability without running a workload.

- [x] Add tests for registry contents with optional adapters absent, repeated allocator selection, unknown ids, and requested-but-unavailable ids.
- [x] Add alignment and allocate/free pairing tests for every adapter present in the build.
- [x] Implement mimalloc with its `mi_malloc_aligned`/matching free API and jemalloc with `mallocx`/`dallocx` alignment flags; expose each version string without leaking package paths.
- [x] Detect optional packages only when `MEMGUARD_BENCH_ENABLE_OPTIONAL_ALLOCATORS=ON`; use existing installed packages through CMake/pkg-config and perform no fetch/build. Keep all optional links on the CLI target.
- [x] Add a no-option build check proving the CLI and allocator targets still build without either package.
- [x] Run adapter tests when installed and full Debug CTest on Linux/Windows; commit.

### Task 3: Add deterministic request-cache workload

**Files:**
- Create: `src/benchmark/request_cache.cpp`
- Create: `tests/benchmark/request_cache_test.cpp`
- Modify: `src/benchmark/worker.hpp/.cpp`, `src/cli/main.cpp`, `tests/cli/benchmark_schema.cmake`, `CMakeLists.txt`

**Interfaces:**
- Add workload id `request_cache`, selected by `--workload request-cache`.
- Each worker uses a PMR resource backed by its selected `AllocatorAdapter` and a fixed-seed trace.
- The result records workload operation name, request count, allocation count, eviction count, and checksum.

- [x] Add deterministic workload tests checking the exact operation counts/checksum for a fixed seed and iteration count.
- [x] Add tests asserting identical logical results for system and memguard, independent of worker scheduling.
- [x] Add a test that all allocated PMR objects are destroyed and backend live-allocation counts return to zero after the run.
- [x] Implement request-cache insert, lookup, update, and eviction over deterministic variable-length keys and values; keep each thread's cache state isolated.
- [x] Extend CLI schema tests for request-cache result names, counts, checksum, and per-run latency/memory fields.
- [x] Run benchmark workload and full Debug CTest on Linux/Windows; commit.

### Task 4: Add explicit Linux replacement allocators, final schema, docs, and CI

**Files:**
- Modify: `src/benchmark/process_runner.hpp`, `process_runner_linux.cpp`, `src/cli/main.cpp`, `CMakeLists.txt`
- Modify: `tests/benchmark/worker_protocol_test.cpp`, `tests/cli/benchmark_schema.cmake`
- Modify: `.github/workflows/ci.yml`, `README.md`, `docs/design-coverage.md`, `docs/superpowers/plans/2026-12-08-memguard-build.md`

**Interfaces:**
- Linux accepts `--allocator scudo|hardened_malloc` only with a matching repeated `--allocator-library NAME=PATH` mapping to a local regular file.
- A requested replacement library is placed in the child environment only; child startup verifies it is loaded. The parent allocator and environment remain unchanged.
- Benchmark output remains schema version 1 and additively includes `allocator_version`, per-run `process_memory`, and workload-specific logical counts/checksum. Total output is capped at 1 MiB.

- [x] Add CLI tests for missing/unmatched library mappings, missing files, directory paths, child loader failure, unavailable replacement support on Windows, bounded output, and secret path exclusion. Use a test-only preload fixture to verify child-only loading without requiring Scudo or hardened_malloc in CI.
- [x] Implement Linux child-only `LD_PRELOAD` for the explicit library mapping. Reject unsupported platform use and never guess dependency paths.
- [x] Check result JSON size before writing stdout; failed children or output overflow must leave stdout empty and return a clear nonzero status.
- [x] Add Linux/Windows CI smoke tests for system/memguard pair, churn, and request-cache; timing values are never thresholds. Add an optional-adapter-off build check. Do not install alternative allocator dependencies in normal CI.
- [x] Update README command/options and examples; mark benchmark comparisons as partially covered until alternative allocator results and representative application evidence exist. Update build-plan progress without claiming DESIGN.md targets are met.
- [x] Run Linux and Windows Debug, Release, and sanitizer-compatible suites. Verify the CLI/shared allocator builds and links without optional allocators. Commit.

### Task 5: Record resident memory at staged fragmentation holes

**Files:** `src/benchmark/worker.hpp/.cpp`, `src/cli/main.cpp`, `tests/benchmark/worker_protocol_test.cpp`, `tests/cli/benchmark_schema.cmake`, benchmark evidence and README.

- [x] Add a failing worker test requiring process RSS immediately before staging and after half the allocation population has been released.
- [x] Extend the bounded worker record protocol and capture both snapshots without changing the timed probe loop or existing logical checksums.
- [x] Serialize the staged process-resident values and signed delta per run for every allocator; use `null` when the host cannot report them. Keep Memguard-only span counters separately named.
- [x] Verify JSON schema and matched request/allocation counts and checksums across system and Memguard on Windows; optional-backend cross-host runs remain pending.
- [x] Run the native Linux and Windows allocator studies; publish raw results, paired deltas, and limitations. Keep allocator-wide fragmentation gate open because this process-level measure is not an allocator-internal fragmentation counter.
- [x] Run focused tests and supported Linux/Windows CI; commit.

## Verification

- Existing benchmark schema regression tests remain green for default `pair` and `churn` commands.
- The same deterministic request-cache trace yields the same logical counts/checksum across all installed adapters.
- Optional backend absence never breaks default configuration/build; explicit unavailable requests fail clearly.
- Child replacement libraries load only for the intended Linux worker process; no network or guessed path is used.
- Per-run RSS is process-level; only supported allocator-specific statistics appear; no absolute dependency path is serialized.
- Linux/Windows CI runs functional smoke tests without timing thresholds. Performance claims remain unverified until documented repeated measurements on target hardware.

## Decisions

- The user approved the in-repo optional-adapter design after selecting benchmark comparisons.
- The user asked for subagent-driven implementation and review. Each task will be implemented and reviewed before the next.
- mimalloc/jemalloc are optional direct-API adapters; Scudo/hardened_malloc are Linux-only explicit child-process replacements.
- macOS work remains deferred.
