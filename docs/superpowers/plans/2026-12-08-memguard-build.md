# memguard Full Build Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement the memguard design as a usable, documented, cross-platform C++20 heap hardening library with C/C++/Rust interfaces, a CLI, diagnostics, configuration, benchmarks, and release automation.

**Architecture:** Keep a small dependency-free C++20 core behind platform virtual-memory and synchronization adapters. Build separate allocator, metadata, policy, runtime, bounded diagnostics/reporting, C ABI, C++ wrapper, CLI, and Rust crate targets. Treat feature coverage and platform support as explicit capabilities, and report limitations instead of claiming unsupported behavior.

**Tech Stack:** C++20, CMake, CTest, C ABI, C++ standard library, Windows VirtualAlloc, POSIX mmap/mprotect, Rust stable, GitHub Actions.

**Spec:** `DESIGN.md`

## Global Constraints

- Native implementation: C++20; build: CMake and CTest.
- Initial native implementation target: Linux and Windows x86-64; do not implement, build, or test macOS until requested.
- Public C ABI must not allow exceptions to cross the boundary; failed realloc preserves the original allocation.
- Configuration schema version is 1; memory contents and environment variables are excluded from reports by default.
- Diagnostics and quarantine are bounded; event loss is reported.
- The runtime is an in-process heap hardening aid, not a sandbox or universal memory safety system.
- No mandatory telemetry, cloud service, daemon, or container dependency.
- Third-party dependencies require a concrete need; prefer the standard library and OS APIs.
- Keep the GitHub repository current with each coherent, verified implementation increment.

## Review Focus

- Size and alignment overflow must fail without corrupting allocator state; checked-arithmetic and API boundary tests cover both.
- A failed realloc must leave the old pointer and contents usable; allocator failure-injection tests cover it.
- Concurrent lifecycle operations must not duplicate ownership or corrupt accounting; multithreaded lifecycle tests cover it.
- Unknown or invalid security-sensitive TOML settings must be rejected before initialization; parser/profile tests cover it.
- Exhausted event and quarantine capacity must stay bounded and visibly report dropped events or degraded coverage; diagnostics and resource-bound tests cover it.

---

## File Structure

- `include/memguard/`: public C, C++, and core headers.
- `src/core/`, `src/alloc/`, `src/meta/`, `src/guard/`, `src/quarantine/`: checked math, allocation, ownership records, guard mappings, delayed reuse.
- `src/platform/`: narrow OS virtual-memory and page capability implementations.
- `src/runtime/`, `src/policy/`: initialization, immutable configuration, protection profiles.
- `src/trace/`, `src/report/`, `src/symbol/`: bounded events, JSON/SARIF output, offline symbol support.
- `src/abi/`, `src/cli/`: exception-safe C API and command line.
- `bindings/c/`, `bindings/cpp/`, `bindings/rust/`: native integration examples and Rust safe wrappers.
- `tests/`: unit, lifecycle, concurrency, protection, ABI, compatibility, parser, and regression tests.
- `benchmarks/`, `fuzz/`, `examples/`, `configs/`, `schemas/`, `docs/`, `packaging/`, `.github/workflows/`: user integration, reproducible measurement, validation, and release materials.

## Tasks

### Task 1: Build foundation and checked core

Files: `CMakeLists.txt`, `CMakePresets.json`, `include/memguard/core/checked_math.hpp`, `tests/unit/core/checked_math_test.cpp`, `.gitignore`.

- [x] Add a dependency-free CTest harness and C++20 static/shared library targets.
- [x] Add tests for checked add/multiply, zero, exact maximum, and overflow.
- [x] Implement constexpr checked arithmetic and rerun the tests.
- [x] Configure debug, release, sanitizer, and benchmark presets.
- [x] Build and run CTest on Windows x64; commit and push.

Verification recorded: `cmake --preset debug`, `cmake --build --preset debug --parallel`, `ctest --preset debug` (1/1 passed), and `cmake --install out/build/debug --prefix out/install/debug` on Windows x64.

### Task 2: Platform memory and bounded metadata

Files: `src/platform/`, `src/meta/`, `include/memguard/core/`, `tests/unit/platform/`, `tests/unit/meta/`.

- [x] Add native page-size, reserve, commit/protect, and release APIs for Windows and Linux.
- [x] Add bounded ownership records stored separately from user payloads, synchronized lifecycle transitions, and capability reporting.
- [x] Test page alignment, invalid ranges, protection changes, resource-size overflow, capacity exhaustion, record reuse, and concurrent lifecycle transitions on Windows x64.
- [x] Build and run CTest on Windows and Linux native CI runners; commit and push.

Verification recorded: `cmake --preset debug`, `cmake --build --preset debug --parallel`, and `ctest --preset debug` (3/3 passed) on Windows x64.
GitHub Actions run `48138940808` passed on both Linux x64 and Windows x64, including configure, build, and test steps.

### Task 3: Allocator lifecycle and protection profiles

Files: `src/alloc/`, `src/guard/`, `src/quarantine/`, `src/policy/`, public core headers, `tests/correctness/`, `tests/concurrency/`, `tests/protection/`.

- [x] Add fixed-capacity 64 KiB slabs for unguarded requests through 2 KiB and alignment through 64 bytes; keep guarded, larger, and over-aligned requests on dedicated mappings. Classes and thresholds are provisional.
- [x] Add fixed-capacity 1 MiB medium spans with bounded free-range splitting/coalescing; thresholds are provisional and still need representative workload measurements.
- [x] Implement selective guarded allocations, checked redzones, secure clearing, and bounded quarantine; slab quarantine retains blocks logically without page-protecting shared pages.
- [x] Cover failed oversized realloc preservation, double free detection while quarantined, and retryable busy shutdown when allocations remain live.
- [x] Classify `realloc` on a retained released pointer as a double free and emit the matching diagnostic event.
- [x] Verify all-guard mode routes small requests to dedicated guarded mappings and updates live guard utilization.
- [x] Add seeded property-style allocation/free/realloc sequences that check alignment, content preservation, live statistics, and heap invariants.
- [x] Cover lifecycle, invalid/double free while tracked, checked overflow, failed realloc preservation, concurrency, guards, redzones, and bounded capacity exhaustion.
- [x] Add OS virtual-memory failure injection for allocator reservation/commit fallback paths.
- [x] Commit and push the verified allocator increments.

### Task 4: Versioned configuration and runtime

Files: `configs/`, `schemas/`, `src/policy/`, `src/runtime/`, `tests/unit/config/`, `tests/unit/runtime/`.

- [x] Implement TOML schema version 1 parsing, profile defaults, bounded limits, and rejection of all unknown keys, including when runtime `strict=false`.
- [x] Define configuration call precedence: each API mutation replaces the full snapshot; TOML applies profile defaults then explicit file fields. C ABI tests verify order across profile selection and TOML loading.
- [x] Enforce mandatory virtual-memory capability checks and report the unavailable optional thread cache as degraded; stack capture is now implemented for requested modes.
- [x] Test the documented config, defaults for every profile, malformed/unsupported schema, duplicate/unknown keys, invalid types, limits, compatibility rules, comments, strings, privacy defaults, and direct typed-config enum/schema validation.
- [x] Run a deterministic parser fuzz-smoke across a valid seed's single-byte mutations and truncations plus 2,048 bounded random byte inputs; accepted values are revalidated.
- [x] Fuzz-smoke allocation size and alignment boundaries plus 4,096 seeded request combinations under a fixed allocation budget; check zeroing, error classes, alignment, deallocation, and heap invariants.
- [x] Reject schema-v1 requests to include memory contents, environment values, or absolute paths until report sources support them.
- [x] Test initialization failures, strict-mode rejection of unavailable requested features, and explicitly reported non-strict degradation.
- [x] Commit and push.

Verification recorded: `memguard_config_test` passes on Windows x64; the current full debug/release/sanitizer runs cover the configuration CTest.

### Task 5: Bounded diagnostics and reports

Files: `src/trace/`, `src/report/`, `src/symbol/`, `tests/diagnostics/`, `schemas/`.

- [x] Add a fixed-capacity MPMC event ring with loss counting and privacy-safe numeric event records.
- [x] Add allocator counters, report event loss from the drop counter, and produce bounded offline JSON reporting with privacy-safe defaults.
- [x] Honor `allocation_tracking = false` by suppressing routine lifecycle events while retaining safety/protection events and allocator metadata.
- [x] Add SARIF output with confidence/severity/action fields and explicit report diagnostics.
- [x] Add emergency fault-safe reporting boundaries that avoid locks, ordinary allocation, and symbolization.
- [x] Capture bounded Linux/Windows return addresses for configured stack-trace modes and include them in bounded JSON/SARIF event properties.
- [x] Add Linux SIGSEGV and Windows access-violation notification with a fixed generic message, previous-handler chaining, shutdown restoration, and explicit degraded coverage on install failure.
- [x] Test event FIFO, capacity/loss count, reuse, vocabulary, and concurrent producer/consumer behavior.
- [x] Test report byte limits, JSON/SARIF escaping, privacy exclusions, and failure isolation.

Verification recorded for the event buffer slice: Windows x64 direct C++20 compile/run and integrated `ctest --preset debug` (4/4 passed).
- [x] Commit and push.

### Task 6: Stable C ABI and language adapters

Files: `include/memguard/memguard.h`, `src/abi/`, `include/memguard/memguard.hpp`, `bindings/c/`, `bindings/cpp/`, `bindings/rust/`, `tests/abi/`, `tests/compatibility/`.

- [x] Define opaque config/stats lifetimes and accessors, null/zero semantics, error codes, and thread-safety contracts.
- [x] Implement exception-contained ABI calls; C++ RAII and allocator adapters; Rust ownership wrappers.
- [x] Complete the current C ABI portability review before any v1.0 stability commitment: status/profile values use fixed-width 32-bit integer types, Windows exports explicitly use cdecl, and a `/Gz` caller fixture passes on the Windows x64 CI runner. Linux and Windows C/Rust/C++ integration tests pass. Shared-library exports are restricted to the annotated C API with a Linux ELF export-table test, and report/shutdown operations are serialized. C++ standard-library edge cases remain under review.
- [x] Compile and run independent C, C++, and Rust clients; verify matching ownership paths.
- [x] Commit and push.

Progress note: native C and C++ fixtures pass, and the Rust wrapper integration tests pass against the MSVC shared library. The opt-in Rust global allocator uses inline per-block ownership metadata, supports zero-size and over-aligned layouts, and is covered by Linux/Windows CI. Cross-platform ABI review and C++ standard-library edge cases remain open.

### Task 7: CLI, examples, and benchmarks

Files: `src/cli/`, `examples/`, `benchmarks/`, `docs/api/`, `docs/platform/`.

- [x] Implement `version`, `capabilities`, `doctor`, and `config validate`; capability output reports partial profile coverage and `doctor` limits claims to the virtual-memory checks it runs.
- [x] Implement bounded report inspection/formatting and a deterministic benchmark.
- [x] Implement an explicitly linked application launch command; `report` reads the persisted JSON or SARIF artifact from the configured diagnostics output directory.
- [x] Preserve child exit status and distinguish launcher errors; reject unsupported integration instead of implying arbitrary binary protection.
- [x] Add runnable C ABI and C++ RAII examples; the benchmark prints repeated throughput runs and sampled p50/p95/p99 latency for deterministic pair, churn, and request-cache comparisons.
- [x] Verify CLI success/error cases and package its early command set; CTest covers success, invalid schema, and downstream static/shared linking.
- [x] Verify report inspection/formatting, benchmark, and C/C++ samples; CTest builds and runs the samples.

Progress note: `inspect` validates bounded JSON syntax, the schema-v1 root and event fields, duplicate keys, UTF-8, nesting depth, and the 1 MiB file limit. The `report` command selects the persisted JSON or SARIF file from `diagnostics.output`, reads no more than the configured limit or 1 MiB, and reports missing or oversized artifacts. CLI tests cover both matching formats, missing format-specific artifacts, and both bounds. Bounded JSON/SARIF output and benchmark pair, 16-slot live-set churn, and deterministic request-cache workloads are covered by CLI tests. The benchmark includes repeated throughput runs, sampled latency percentiles, a deterministic size mix from 16 bytes to 64 KiB, configurable multi-thread contention, OS release, CPU model, and the detected logical processor count. Windows/Linux benchmark JSON also records per-worker process RSS and the CLI process-level before/after/high-water snapshots. Memguard measurements additionally report peak live requested bytes and medium-span pool free-range fragmentation, excluding slabs, quarantine, and dedicated mappings. Optional mimalloc/jemalloc adapters are tested with locally installed packages; Scudo/hardened_malloc can be selected only through an explicit Linux library mapping, with CI validating worker-only preload using a test fixture. No production replacement-allocator results are claimed. Whole-allocator fragmentation, representative application evidence, and measured allocator comparisons remain open.

Diagnostics progress: the C/C++ statistics API now reports span-pool free bytes, the largest contiguous range, and free bytes outside that range. The estimate excludes slabs, quarantined spans, dedicated mappings, and process RSS. The span-pool unit test verifies separated free ranges and coalescing; C ABI tests verify the exported accessors. This increment added capture of up to eight raw return addresses for selected events in sampled/all modes and serialized them in JSON and SARIF on Linux and Windows. The later offline-symbolization increment added module bases to those reports and `memguard symbolize` to resolve functions and source lines from explicit local symbol images on Linux and Windows x86-64.

Memory accounting progress: the C ABI, JSON/SARIF reports, and benchmark results now include allocator-owned reserved virtual bytes plus an estimate of remaining reserved space and allocator overhead after live requested bytes and quarantine are subtracted. The estimate includes redzones, guards, alignment slack, and unused pool capacity; it is not pure fragmentation. Debug and Release CTest pass 51/51; Sanitizer CTest passes 50/50 on Windows x64.

Reports now include the allocator statistics snapshot in JSON diagnostics and SARIF run properties while retaining schema version 1 and accepting older reports. The fields remain bounded by the configured report byte limit.

Fault-notification progress: added a generic suspected-access-fault message using Linux SIGSEGV chaining and Windows vectored exception handling. Child-process tests cover direct and launched faults, plus handler removal after shutdown. Installation failure is reported as degraded coverage. The sanitizer preset disables the process-wide handler so AddressSanitizer keeps its own diagnostics; Debug CTest passed 47/47 and sanitizer CTest passed 46/46 on Windows. Native Linux CI passed; macOS remains deferred as requested.

### Task 8: CI, packaging, security documentation, and release gates

Files: `.github/workflows/`, `packaging/`, `README.md`, `SECURITY.md`, `CONTRIBUTING.md`, `CHANGELOG.md`, `LICENSE`, `docs/`.

- [x] Add native CI for Windows x64 and Linux x64; CI reports native builds/tests separately per runner.
- [x] Add install/export/package metadata and build a static and shared downstream CMake consumer with `find_package(memguard CONFIG REQUIRED)`.
- [x] Add tag-triggered Rust dependency audit, CycloneDX SBOM generation with non-placeholder SHA-256 validation, and signed GitHub provenance attestations for Linux/Windows release archives; manual native package/SBOM validation passed and both provenance and SBOM attestations verified for each platform archive. Tag-triggered publication remains unrun.
- [x] Document the threat model, limitations, support matrix, ABI/ownership rules, performance goals as unverified targets, and release review gates.
- [x] Run the full supported Linux/Windows x86-64 build, tests, fuzz smoke checks, examples, and packaging checks; review every design requirement; commit and push. See [design-coverage.md](../design-coverage.md) for per-section status and remaining work.

ARM64 follow-up: native Linux ARM64 and Windows ARM64 launcher support passed full hosted CTest and Rust integration in [CI run 48238156332](https://github.com/k18labs/memguard/actions/runs/48238156332). Workflow-dispatch built and attested native Linux/Windows x86-64 and ARM64 packages in [run 48239384395](https://github.com/k18labs/memguard/actions/runs/48239384395); tag-triggered publishing remains a separate release gate.

## Verification

- Each task's CTest/build command must pass on its target runner before the task is committed and pushed.
- The last verification must cover the full supported build/test matrix, C/C++/Rust integrations, CLI fixtures, configuration validation, and package outputs.
- Maintain the explicit requirement checklist in `docs/design-coverage.md`; an unavailable or unvalidated platform stays unsupported in the published support matrix.

## Decisions

- Implementation proceeds in coherent slices because the design covers multiple independently testable subsystems. This preserves the requested complete scope while keeping every pushed state buildable.
- Initial integration remains explicit linking, as specified; the launcher must validate support and never imply that arbitrary binaries are instrumented.
- Performance thresholds in `DESIGN.md` remain goals until reproducible benchmark evidence exists.
- macOS development and CI are explicitly deferred by the user; no macOS implementation or validation is part of this plan.
- The schema-v1 parser rejects every unknown key even with `strict=false`. This avoids silently accepting misspelled hardening fields. At runtime, strict mode rejects initialization when explicitly requested thread-cache support is unavailable. Automatic fault notifications remain optional and report `PROTECTION_DEGRADED` if installation fails. Mandatory virtual-memory protections always reject initialization when absent.
