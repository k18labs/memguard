# Memguard Benchmark Comparisons Design

**Status:** Approved. The user selected benchmark comparisons and approved the in-repo optional-adapter approach; exact CLI details remain implementation choices within this design.

## Intent

Extend the existing `memguard benchmark` so users can compare memguard and other compatible allocators on the same repeatable workloads, including at least one application-style allocation workload. The output must describe the machine, allocator, workload, and measurement limits so the results are useful without implying universal performance claims.

## Current state

`memguard benchmark` currently compares the platform allocator with memguard for synthetic allocate/write/free pairs and a 16-slot live-set churn workload. It records repeated throughput, sampled latency percentiles, process RSS snapshots, host/compiler metadata, and selected memguard statistics. The existing documentation correctly says whole-allocator fragmentation, representative workloads, alternatives, and scaling evidence remain open.

## Goals

- Preserve existing `pair` and `churn` behavior and JSON consumers.
- Add deterministic application-style allocation workloads using the same operation trace for each backend.
- Support optional allocator adapters for mimalloc and jemalloc where available, alongside the existing platform allocator and memguard.
- Provide an isolated child-process mode so each allocator's RSS and high-water measurements are not combined with another allocator run.
- On Linux only, allow explicit user-supplied process-replacement libraries for Scudo and hardened_malloc where compatible. Do not download, install, or guess paths for them.
- Emit per-backend results, backend/version/configuration metadata, run variability, latency and throughput, process memory snapshots, and backend-specific allocator statistics only where they are actually available.
- Keep normal builds and CI independent of alternative allocator packages. CI verifies workload correctness and output schema with system/memguard; performance numbers are informational and never pass/fail thresholds.
- Document the workload, platform, allocator, compiler, build mode, and limits so results can be reproduced.

## Non-goals

- Do not claim the provisional application-overhead or RSS targets in `DESIGN.md` are met by microbenchmarks.
- Do not compare security strength or claim that one allocator is safer based on timing results.
- Do not require network access, fetch allocator sources during configure/build, or add allocator dependencies to `memguard_core`.
- Do not add macOS work. Do not claim ARM64 support without native validation.
- Do not promise every alternative allocator on every platform. Unsupported backends must be omitted or reported unavailable.
- Do not collect telemetry or publish results automatically.

## Approaches considered

1. **In-repo optional adapters and deterministic workloads (recommended default).** Add a backend interface to the existing benchmark, keep system/memguard built in, detect or accept local mimalloc/jemalloc installs, and run one backend/workload per child process. Linux process-replacement allocators can be selected through explicit library paths. This reuses existing reporting and provides repeatable cross-backend workloads, but backend availability varies by platform and requires careful isolation.
2. **External benchmark suite integration.** Run independently maintained application suites and capture allocator results with scripts. This offers broader workloads, but introduces external versioning and setup dependencies and makes per-allocator traces less uniform.
3. **System-versus-memguard representative workload only.** Add a request-cache style workload with the current two allocators, deferring alternatives. This has the smallest implementation cost, but leaves the explicit alternative-allocator comparison in `DESIGN.md` unmet.

Approach 1 is selected.

## Proposed interface and workload behavior

- Extend `memguard benchmark` with repeatable allocator selection while keeping today's default pair/churn output compatible. The implementation may choose exact option spelling after inspecting existing CLI conventions.
- Add a deterministic request-cache workload that creates, looks up, updates, and evicts variable-size keys and values through an allocator-aware PMR resource. Use a fixed seed and operation count; record logical operations and allocation counts.
- Use direct prefixed allocator APIs for coexisting backends (for example, mimalloc's `mi_malloc`/`mi_free` and jemalloc's `mallocx`/`dallocx`). Use the same wrapper contract and alignment behavior across backends.
- Execute each backend/workload/repeat in a child process. The parent aggregates result records and child exit status. Linux preload backends are used only in a child configured with an explicit local library path. Windows only advertises backends supported by its installed dependencies.
- Perform warm-up separately from timed iterations. Record raw repeated runs and summarize median and percentile spread; do not suppress outliers.
- Keep existing result fields stable. Add a versioned benchmark-result extension for workload identity, allocator identity/version/configuration, per-run process metrics, and availability/skip reason. The writer remains bounded.
- Measure process RSS and high-water RSS inside each child. Label these as process-level values; for direct-API adapters they include the process runtime's own allocations. Include allocator-owned statistics only for memguard or an alternative that exposes a reliable supported API.
- Missing optional allocators do not break configuration or builds. The CLI lists installed/available backends and reports an actionable unavailable result when a requested backend is missing.

## Fairness and safety constraints

- Run identical operation traces and data seeds for each selected backend.
- Record build mode and protection settings. Compare equivalent protection settings only when the allocator supports them; otherwise state the difference.
- Keep worker processes bounded by explicit iteration, repeat, thread, data-size, and wall-time limits.
- Ensure allocations and frees use the same backend. Validate alignment and allocation failure paths. Do not allow interposed replacement allocators to affect the parent process.
- Use synthetic in-repo data, not user files or environment contents.
- Do not include absolute dependency paths in result JSON.
- Benchmark code remains outside the allocator core and does not change runtime allocator policy.

## Validation

- Unit/integration tests for each built-in backend and deterministic workload output.
- CLI tests for missing/unknown backends, invalid limits, child failure, malformed worker output, and output bounds.
- Smoke comparison in Linux and Windows CI using system and memguard only; CI checks correctness/schema, not timing thresholds.
- Optional local tests when mimalloc/jemalloc packages are present; Linux replacement-backend tests require explicit locally supplied libraries.
- Verify child process memory reporting, isolation, and cleanup after failure.
- Run Debug, Release, and sanitizer-compatible suites on Linux and Windows. Add targeted tests for the no-optional-backends build.
- Update README and `docs/design-coverage.md` with exactly which allocator backends and workloads were verified, without marking representative application or full fragmentation goals complete prematurely.

## References for adapter feasibility

- [mimalloc library API](https://github.com/microsoft/mimalloc) exposes prefixed allocation functions that can coexist with other allocators in one program.
- [jemalloc manual](https://jemalloc.net/jemalloc.3.html) documents the `mallocx`/`dallocx` API and alignment flags.
- [LLVM Scudo usage](https://llvm.org/docs/ScudoHardenedAllocator.html) documents standalone builds and dynamic preload usage.
- [GrapheneOS hardened_malloc](https://github.com/GrapheneOS/hardened_malloc) documents dynamic-library replacement on supported Linux libc environments.

## Remaining choices for implementation

The implementer may settle the exact CLI option spelling, result extension field names, and which locally installed versions are detected, as long as compatibility, determinism, bounds, platform limits, and no-network defaults above hold.
