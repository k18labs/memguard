# memguard — Technical Design Specification

**K18Labs | v0.1.0-draft | Implementation specification**

Memory hardening, allocation management and runtime diagnostics for native applications.

## 1. Project identity

| Property | Decision |
|---|---|
| Repository | `k18labs/memguard` |
| Implementation | C++20 |
| Build | CMake, CTest |
| License | Apache-2.0 |
| CLI | `memguard` |
| Library | `libmemguard` / `memguard.dll` |
| Platforms | Linux and Windows; macOS deferred |
| Architectures | x86-64, ARM64 |
| Configuration | TOML, versioned |
| Reports | JSON, optional SARIF |
| Branding | M4 protected core; #F87171 accent, #EDEDED strokes |

## 2. Vision and scope

Provide a standalone, locally operated framework combining production heap hardening, runtime protection and development diagnostics. Support C, C++ and Rust callers through the C ABI and language adapters. The stable binary compatibility promise applies to the C shared-library ABI beginning at v1.0; the C++ adapter is source-compatible within a major version without a cross-compiler binary ABI promise, and Rust bindings follow the documented C ABI. No cloud service, daemon, mandatory telemetry or container dependency. Prioritize correctness, compatibility, bounded resource consumption and transparent reporting of protection coverage.

Non-goals for the initial release: universal memory safety, arbitrary binary instrumentation, stack checking, uninitialized-read detection, data-race detection, kernel protection, and hostile-process containment. An allocator is not a sandbox.

## 3. Language and build architecture

C++20 is the selected implementation language, not a claim of superiority in measured performance. Use RAII for resource ownership, explicit lifetime contracts, checked arithmetic, narrow platform abstractions and compile-time assertions. Prefer simple types and small dependency surfaces. Avoid dynamic allocation in allocator bootstrap, critical failure handling and allocator-internal bookkeeping paths. Do not allow exceptions across the C ABI. Keep exception and RTTI requirements out of the allocator core where practical; tooling may use standard library facilities. No handwritten assembly unless measurements justify it.

CMake targets separate the core, platform adapters, runtime, public ABI, diagnostics and CLI. Support Clang, GCC and MSVC on appropriate platforms. Use CMake presets for debug, release, sanitizer and benchmark builds. Publish static and shared library variants with explicit compatibility documentation.

## 4. Architecture

```mermaid
flowchart TD
    A[C / C++ / Rust applications] --> B[Stable C ABI and native adapters]
    B --> R[Runtime coordinator]
    R --> C[Allocator core]
    R --> P[Protection and policy]
    C --> M[Metadata and lifecycle]
    P --> Q[Quarantine and guarded allocations]
    C --> D[Bounded diagnostics]
    P --> D
    C --> O[Platform abstraction]
    Q --> O
    O --> L[Linux]
    O --> W[Windows]
    O --> X[macOS deferred]
    D --> E[Offline reporting and symbolization]
```

All allocation and protection operations occur locally in the application. No IPC on the allocation fast path. Dependencies flow from public interfaces to runtime to core and platform primitives; reporting must not introduce recursive allocator dependencies.

| Module | Responsibility |
|---|---|
| core | Shared types, checked arithmetic, invariants |
| alloc | Allocation, alignment, resizing and release |
| meta | Allocation ownership and lifecycle records |
| guard | Guard pages and boundary validation |
| quarantine | Bounded delayed reuse |
| runtime | Initialization and lifecycle coordination |
| policy | Validated protection profiles |
| trace | Bounded event collection and counters |
| report | Structured diagnostics |
| symbol | Offline stack symbolization |
| platform | OS-specific virtual memory and synchronization |
| abi | Public C interface |
| cli | Launch, inspect, validate and benchmark |
| sdk | C++, C and Rust adapters |

## 5. Allocator design

Use size-class slabs for small allocations, spans for medium allocations and dedicated virtual mappings for large or guarded allocations. Determine size thresholds empirically. Keep metadata separate from application payloads. Track requested size, alignment, ownership and lifecycle state. Validate arithmetic before requesting memory. Support multithreaded use, standard alignment, zero-initialized allocation, resizing and documented out-of-memory behavior.

Allocation lifecycle: available → allocated → released → quarantined → reusable or unmapped. State transitions must be synchronized. Thread caches are optional optimizations introduced only after correctness testing. Bound caches and quarantine independently. Do not claim stale-pointer detection after an address has been reused.

Guard pages provide page-granularity protection; redzones detect corruption when checked, not necessarily at the moment of access. Dedicated guarded mappings should be selective to control overhead. Separate metadata reduces accidental corruption but is not a security boundary against arbitrary in-process code execution.

## 6. Runtime protection and coverage

| Mechanism | Purpose | Limitation |
|---|---|---|
| Guard pages | Detect accesses to inaccessible pages | Page granularity |
| Redzones | Detect boundary corruption | Requires validation |
| Quarantine | Delay reuse of freed memory | Partial temporal protection |
| Metadata validation | Detect inconsistent allocator state | Limited to tracked state |
| Secure clearing | Reduce retention of sensitive data | Cannot erase external copies |
| Allocation budgets | Bound tracked allocations | Not a process-wide memory limit |
| Non-executable heap | Avoid executable allocator mappings | Does not govern unrelated mappings |

The fault-address registry serializes writers independently of allocator shard locks. Fault handlers read its atomic snapshot without waiting; a read overlapping any update is classified as suspected and is not retried.

Directly validate tracked invalid frees, double frees where lifecycle information remains available, and allocation-size overflow. Provide partial detection of heap out-of-bounds access and use-after-free. Report outstanding allocations without automatically labeling every live allocation a leak. Stack corruption, uninitialized reads and comprehensive access checking require future instrumentation.

## 7. Security model

The trusted computing base includes the kernel, platform APIs, compiler and memguard runtime. The intended threat model is accidental memory errors and mitigation of supported heap corruption risks. A hostile process with arbitrary execution may interfere with an in-process runtime. Use a separate sandbox or VM for hostile workloads.

Mandatory protections must fail initialization if unavailable. Optional features may degrade only with explicit reporting. Confirmed critical corruption or metadata inconsistency must terminate execution; diagnostic failure must not suppress enforcement. Ordinary allocation failure follows the documented API contract. Unsupported configurations are rejected. No mandatory telemetry; diagnostic memory contents and environment variables are excluded by default.

When `runtime.strict = true`, initialization also fails if an explicitly requested optional feature is unavailable. With `strict = false`, the runtime continues and emits a `PROTECTION_DEGRADED` event for each unavailable optional feature. Automatically enabled fault notifications are optional rather than a configuration request, so an installation failure emits `PROTECTION_DEGRADED` and startup continues in either mode. Mandatory virtual-memory capability checks always fail initialization regardless of this setting. Unknown configuration keys are rejected in both modes.

## 8. Protection profiles

| Feature | Performance | Balanced | Hardened | Diagnostic |
|---|---|---|---|---|
| Ownership validation | Yes | Yes | Yes | Yes |
| Metadata integrity | Yes | Yes | Yes | Yes |
| Quarantine | No | Yes | Yes | Yes |
| Redzones | No | Yes | Yes | Yes |
| Guarded allocations | No | Sampled | Increased | Increased |
| Detailed tracing | No | Optional | Optional | Yes |

Balanced is the proposed default. Custom profiles must specify bounded resource limits. Security-sensitive configuration is immutable after initialization unless a safe transition is explicitly documented. Profiles are not quantified security guarantees.

## 9. Platform abstraction

| Capability | Linux | Windows | macOS (deferred) |
|---|---|---|---|
| Virtual memory | mmap | VirtualAlloc | Deferred |
| Page protection | mprotect | VirtualProtect | Deferred |
| Release | munmap | VirtualFree | Deferred |
| Fault notification | POSIX signals | Windows exceptions | Deferred |
| Symbols | DWARF | PDB | Deferred |
| Integration | ELF linking | Explicit linking | Deferred |

Expose page size, allocation granularity, supported protection flags and diagnostic capabilities. Linux and Windows x86-64 were the initial implementation targets. Linux and Windows ARM64 have completed native validation; release support floors are listed in `docs/platform/support-matrix.md`. macOS remains deferred at the user's direction and has no support claim. Windows CRT and DLL ownership rules are documented. Never claim parity based solely on successful compilation.

## 10. Public API contracts

Proposed C header surface:

```c
#include <stddef.h>
typedef struct mg_config mg_config_t;
typedef struct mg_stats mg_stats_t;
int mg_initialize(const mg_config_t *config);
void *mg_malloc(size_t size);
void *mg_calloc(size_t count, size_t size);
void *mg_realloc(void *ptr, size_t size);
void mg_free(void *ptr);
void *mg_aligned_alloc(size_t alignment, size_t size);
int mg_get_stats(mg_stats_t *stats);
int mg_validate_heap(void);
int mg_flush_reports(void);
```

Opaque configuration and statistics types require documented creation, destruction and accessor APIs before ABI stabilization. Define null handling, zero-size requests, alignment constraints, overflow and failed realloc semantics. A failed resize must preserve the original allocation. Allocation and release must use matching ownership domains. Define thread safety and initialization ordering. Do not unwind exceptions across ABI boundaries.

C++ adapters should support RAII ownership and standard allocator interfaces, including alignment and appropriate allocation failure semantics. Rust bindings should provide explicit ownership wrappers and optional global allocator integration. The stable C shared-library ABI begins at v1.0; internal layouts are never public contracts. C++ source compatibility and Rust wrapper compatibility are separate API promises, as defined in [`docs/api/abi-policy.md`](docs/api/abi-policy.md).

## 11. CLI

```text
memguard run -- ./application
memguard run --profile hardened -- ./application
memguard run --config memguard.toml -- ./application
memguard inspect report.json
memguard report --format json
memguard config validate memguard.toml
memguard capabilities
memguard benchmark
memguard doctor
memguard version
```

The launcher must verify supported integration rather than promise arbitrary executable compatibility. Explicit linking is the initial supported path. Preserve application exit status where practical and distinguish launcher errors. Report commands operate on locally generated diagnostic data.

## 12. Configuration

```toml
schema_version = 1
[runtime]
profile = "balanced"
strict = true
[allocator]
thread_cache = false
metadata_validation = true
[protection]
guard_pages = "sampled"
redzones = true
quarantine = true
secure_clear = false
[quarantine]
max_bytes = 67108864
[diagnostics]
enabled = true
allocation_tracking = true
stack_traces = "sampled"
format = "json"
output = "./memguard-reports"
max_report_bytes = 1048576
[privacy]
include_memory_contents = false
include_environment = false
include_absolute_paths = false
[limits]
max_tracked_bytes = 1073741824
```

Validate schema versions, types, bounds and incompatible combinations before initialization. Reject unknown security-sensitive fields. Document precedence between explicit API configuration, file configuration and profile defaults. The example values are proposed defaults, not measured optimums.

`runtime.strict` controls runtime degradation as described in Section 7. It does not change parser behavior: unsupported, unknown or misspelled keys are rejected in both strict and non-strict configurations.

## 13. Diagnostics and observability

Use bounded event buffers and counters. Separate event collection from expensive processing and symbolization. Report event loss rather than silently presenting incomplete traces as complete. Collect allocation counts, live bytes, peak bytes, quarantine consumption, fragmentation estimates, allocation failures, guard utilization, allocator-owned reserved virtual bytes, and a documented estimate of free space plus allocator overhead. Reserved virtual bytes describe address-space reservations rather than physical residency. Optional stack collection must have explicit cost and privacy controls.

Events: ALLOC, FREE, REALLOC, INVALID_FREE, DOUBLE_FREE, MEMORY_FAULT, METADATA_CORRUPTION, OUTSTANDING_ALLOCATION, LIMIT_EXCEEDED, PROTECTION_DEGRADED, EVENT_LOSS.

```json
{
  "schema_version": 1,
  "event": "INVALID_FREE",
  "severity": "critical",
  "application": "example-app",
  "profile": "hardened",
  "confidence": "confirmed",
  "action": "terminate",
  "diagnostics": {"stack_trace_available": false}
}
```

This example shows a report with no captured frames. When stack capture is enabled, JSON and SARIF reports serialize up to eight raw return addresses per event in `stack_trace` and the corresponding module bases in `stack_module_bases`. The report sets `stack_trace_available` when it contains captured frames. Module bases are determined after dequeue, outside the allocator and lifecycle locks. The event stores no capture-time image identity, so a replacement image can be associated with a frame if it reuses the address range before dequeue.

`memguard symbolize REPORT [--module-base 0xBASE=IMAGE ...] [--output FILE]` reads either report format and writes a separate JSON result. It retains raw return addresses, known module-relative offsets, and unresolved frames. Linux x86-64 and AArch64 use optional libdwfl for ELF/DWARF lookup, and Windows x86-64 and ARM64 use DbgHelp for PE/PDB lookup. The CLI uses explicit local mappings and caps input and output at 1 MiB each. Source locations contain only basenames and line numbers. Both symbol libraries are isolated from the allocator core. Module and symbol lookup stay outside allocation event producers, allocator enforcement, and emergency fault handling.

Fault reports distinguish suspected from confirmed errors. Generic access violations are not automatically heap overflows. Emergency reporting should use preallocated bounded resources and platform-appropriate fault-safe operations; avoid locks, ordinary allocation and expensive symbolization in sensitive fault contexts. Report processing must never be required for enforcement.

## 14. Performance and benchmarks

Provisional targets: performance profile <=10% application runtime overhead, balanced <=25%, incremental initial RSS <=4 MiB, zero required external services. These are goals, not results. Benchmark against the platform allocator, mimalloc, jemalloc, Scudo and hardened_malloc where compatible. Measure allocation and release throughput, p50/p95/p99 latency, scaling, RSS, virtual address consumption, fragmentation and representative application workloads. Publish compiler, hardware, OS, workload, configuration and repeated-run variability. Compare equivalent protection settings where possible.

The latest native Linux and Windows x86-64 allocator studies, run on merged `main` at `64df1d5`, are recorded in [the benchmark report](docs/benchmark-results/2026-12-09-ci-483828/README.md), with repeated raw samples and host metadata. See the [Linux run](https://github.com/k18labs/memguard/actions/runs/48382883533) and [Windows run](https://github.com/k18labs/memguard/actions/runs/48382887873). The earlier studies remain available [here](docs/benchmark-results/2026-12-09-ci-48356069094/README.md) and [here](docs/benchmark-results/2026-12-09-ci-48342339092/README.md). A 100-pair Windows x64 comparison of vNET production-config validation is in [the vNET CLI report](docs/benchmark-results/2026-12-09-vnet-validation-win-x64/README.md); it covers process startup and config parsing, not network traffic or dataplane work. The vNET authenticated control-plane application study and its Performance-profile diagnostic comparison are recorded in the [benchmark evidence index](docs/benchmark-results/README.md). Balanced throughput and initial RSS miss provisional targets on Windows and WSL2; the Performance control is near system throughput but also misses RSS. WSL2 is not native Linux, and the endpoint is not representative of a stateful or dataplane workload. The application-performance gate therefore remains open. Application-shaped route-index and SQLite-library workloads remain harness studies. Current synthetic throughput and process-RSS measurements do not establish the provisional application-overhead or initial-RSS goals; measured allocation rates are substantially below system allocators in several workloads, but these workloads are not an application overhead measure. Targets and allocator thresholds remain open pending representative application and allocator-wide fragmentation evidence.

A fresh five-pair stateful vNET daemon API run on current `main` (`540349e`) is recorded in the [latest report](docs/benchmark-results/2026-12-10-vnetd-current-main-540349e/README.md), with raw Linux and Windows JSON and process logs. [Workflow 48656457423](https://github.com/k18labs/memguard/actions/runs/48656457423) passed both native jobs. Balanced paired throughput ratios were 0.0384 (0.0366–0.0396) on Linux and 0.0281 (0.0272–0.0296) on Windows; initial working-set increases were 12.61 MiB and 9.97 MiB. The diagnostic Performance profile reached 0.8537 (0.8400–0.8624) and 0.9540 (0.9102–0.9686), while initial working-set increases remained 9.89 MiB and 8.61 MiB. The empty-state control measured ratios of 0.3484 on Linux and 0.2951 on Windows. Identical operation counts and checksums confirm matched stateful traces; the control changes multiple protection settings. These results miss provisional goals and do not close the representative-application gate. The pre-fix seven-repeat allocator study (workflow 48703054259) failed four-worker Balanced pair workloads on Linux and Windows with `out_of_memory` after roughly 12k–15k operations per worker. The metadata table now recycles the oldest reusable entry only when its fixed global pool is full, with active entries protected and retained same-address generations preserved. Deterministic metadata tests cover clustered addresses, over 32,000 lifetime cycles, and concurrent full-pool recycling; local Windows Debug and Release CTest pass 65/65, and the new focused test passed 30 consecutive runs. Hosted workflow [48716096926](https://github.com/k18labs/memguard/actions/runs/48716096926) passed Linux/Windows x64/ARM64 tests, Ubuntu 22.04 compatibility, CodeQL, and allocator-counter checks. Its seven-repeat Linux and Windows allocator studies failed again at different points (Linux four-worker Balanced `pair`, iteration 98,590 in repeat 5; Windows four-worker Balanced `churn`, iterations 187,993 and 188,413 in repeat 1). Earlier workflow [48714681120](https://github.com/k18labs/memguard/actions/runs/48714681120) also failed at different stages and iterations. Bounded local tests pass, but no common cause for the intermittent hosted failures has been established. Balanced repeated-study verification remains open; do not merge or claim completion until the failure is resolved and the seven-repeat native Linux/Windows studies pass. See the [failure and current status report](docs/benchmark-results/2026-12-11-pr13-linux-churn-failure/README.md) and [Balanced sharding plan](docs/superpowers/plans/2026-12-10-balanced-profile-sharding.md).

The preceding current-main five-pair rerun at `bb3634c` remains documented in the [stateful report](docs/benchmark-results/2026-12-10-vnetd-stateful/README.md) and [Performance diagnostic report](docs/benchmark-results/2026-12-10-vnetd-profile-diagnostic/README.md), with raw data linked there. Its different result reinforces the need for repeated evidence and investigation rather than a performance claim.

The fragmentation workload now also records whole-process resident memory immediately before staging and after releasing alternate blocks. Seven-repeat native Linux and Windows x86-64 results, including system malloc and the optional backends available on each host, are in [the staged process-residency report](docs/benchmark-results/2026-12-10-fragmentation-staged-residency/README.md). This provides a consistent process-level observation at the staged-hole point, while Memguard's span counters remain allocator-specific. It does not yet provide comparable allocator-wide fragmentation; that gate remains open.

The fragmentation worker can also report optional backend-native snapshots outside timed workload sections. Mimalloc 3 exposes current normal and huge allocation bytes, reserved bytes, and committed bytes through its thread-heap statistics API; older versions or builds without that API leave these fields unavailable. Jemalloc exposes allocated, active, resident, mapped, and retained bytes after refreshing its statistics epoch. Each field is nullable independently when the backend or version does not expose it. These values are allocator-specific snapshots with distinct semantics and must not be compared as interchangeable definitions of fragmentation. Their presence does not close the allocator-policy gate.

A local WSL2 pair-workload scaling baseline, including raw one- and four-worker runs, is recorded [here](docs/benchmark-results/2026-12-09-local-wsl-pair-scaling/README.md). It is diagnostic local evidence and does not replace native Linux measurements or representative application benchmarks.

A seven-repeat paired WSL2 comparison of the metadata requested-byte accounting change, with raw one- and four-worker runs, is recorded [here](docs/benchmark-results/2026-12-09-local-wsl-metadata-sharding/README.md). The single-worker median was effectively unchanged; the four-worker median improved, while run variability and WSL2 host noise prevent a causal or portable performance claim.

A paired same-host Windows experiment for commit `b193c24` measured 4.4–9.2% higher Memguard median throughput than its parent on pair and request-cache workloads. The [study report](docs/benchmark-results/2026-12-09-local-fast-release-transition-paired/README.md) includes raw runs and limits; it does not establish cross-platform performance or meet the design targets.

## 15. Repository layout

```text
memguard/
  CMakeLists.txt
  CMakePresets.json
  cmake/
  include/memguard/{abi,alloc,core,meta,platform,policy,report,trace}/
  src/{abi,alloc,benchmark,cli,core,meta,platform,policy,report,symbol,trace}/
    platform/linux/
    platform/windows/
    # macOS adapter deferred; directory is not present.
  bindings/{c,cpp,rust}/
  configs/
  tests/{abi,benchmark,cli,compatibility,correctness,diagnostics,fixtures,fuzz,package_consumer,scripts,symbol,unit}/
  examples/
  packaging/
  scripts/
  docs/{api,benchmark-results,platform,release-validation,superpowers}/
  assets/branding/memguard-icon.svg
  .github/workflows/
  DESIGN.md
  README.md
  SECURITY.md
  CONTRIBUTING.md
  CHANGELOG.md
  LICENSE
```

This is the current repository layout. Allocator guards, quarantine, and runtime coordination live within `src/alloc/`, `src/core/`, and `src/platform/`; they are not separate top-level source directories. macOS code and CI are deferred and absent.

## 16. Testing and release gates

Unit tests cover checked arithmetic, alignment, allocation lifecycle and configuration validation. Property tests exercise valid allocation sequences and invariants. Concurrency tests cover ownership transitions and multithreaded workloads. Use isolated synthetic fixtures for protection tests. Test resource exhaustion, initialization failures, reporting failures and bounded event storage. Verify C ABI layout and calling conventions with native clients. Test C++, C and Rust integration independently. Fuzz public parsers and allocation request handling in controlled test harnesses. Run compiler sanitizers on compatible internal test configurations; do not assume allocator replacement is compatible with every sanitizer.

CI matrix: Linux x64/ARM64 and Windows x64/ARM64 with native tests. macOS ARM64/x64 remains deferred at the user's direction. Distinguish cross-build success from native test success. Release gates include regression tests, documented limitations, dependency audit, SBOM, signed provenance and SBOM attestations, and independent security review before production claims. A focused internal Codex Security Standard review of snapshot `b830aa7` found one low-severity C ABI configuration-size issue; it was fixed in `bc201ef` and is summarized in the [review follow-up](docs/security-review/2026-12-09-internal-review-bc201ef.md). The earlier no-findings scan at snapshot `edd67e2` is retained in [its report and canonical artifacts](docs/security-review/2026-12-09-source-only/report.md). Neither internal scan satisfies the independent external review gate.

## 17. Competitive positioning

jemalloc and mimalloc emphasize allocation performance; Scudo and hardened_malloc emphasize heap hardening; ASan and Valgrind emphasize detection and diagnostics. memguard aims to unify configurable hardening and diagnostics across platforms. No claim of superior speed, security or coverage is made without reproducible evidence.

## 18. Roadmap

| Version | Deliverable | Exit criteria |
|---|---|---|
| 0.1 | C++ core and Linux/Windows foundations | Correct allocation, alignment and lifecycle tests |
| 0.2 | Hardening | Guarded allocation, bounded quarantine and corruption handling tests |
| 0.3 | Native integration | C ABI and C++/Rust compatibility fixtures |
| 0.4 | Diagnostics | Bounded collection, reports and fault classification |
| 0.5 | Profiles | Validated configuration and published benchmarks |
| 0.6 | Portability | Native Linux and Windows ARM64 validation; macOS deferred at the user's direction |
| 0.7 | Developer tools | CLI, symbolization and CI integration |
| 0.9 | Release candidate | ABI review, security review and documentation |
| 1.0 | Stable release | Published support matrix and verified release gates |

### Release gate sequence

The current 0.1.0 release candidates establish a pre-stable baseline; they do not close the 0.9 or 1.0 gates. Complete the following sequence before declaring a stable release:

1. **Stable ABI baseline:** decide which C symbols, structures, enum values, ownership rules, and error behavior are frozen; record the ABI versioning and compatibility policy; add ABI/API snapshot checks and public consumer tests for the 1.0 candidate; then generate and publish the first stable ABI baseline from the exact 1.0 release package. There is no prior stable ABI to compare against for the first release. Each later stable release candidate must add compatibility checks against the published baseline for its prior stable major. Until the 1.0 baseline is published, the ABI is pre-stable.
2. **Allocator policy and measurement:** publish workload-derived size-class, span, quarantine, cache, and guard thresholds. Compare whole-process memory overhead and fragmentation against compatible allocators using equivalent settings and representative allocation lifetimes; publish raw data, host/compiler details, and repeated-run variability.
3. **Application evidence:** run representative Linux and Windows application workloads with allocator substitution on/off, identical inputs and protection profiles, and at least five paired repetitions per configuration. Report throughput or runtime, p50/p95/p99 latency where applicable, peak and initial RSS, and failure behavior. Compare the result to the provisional targets in §14 and revise targets only with an explicit rationale; do not describe harness-only results as application evidence.
4. **Independent security review:** provide the complete source, supported-platform configuration, threat model, dependency inventory, and release candidate to an independent qualified reviewer. Track findings to remediation or documented acceptance and publish a scope-and-limitations summary before making production security claims.
5. **Name clearance:** identify intended jurisdictions and goods/services, search official trademark registers and relevant company/name records, and obtain a documented clearance opinion from qualified counsel before investing in a stable public launch under the name.
6. **Release verification:** rerun the supported Linux and Windows native matrix, compatibility and package-consumer checks, dependency audit, SBOM validation, provenance verification, and release artifact digest checks on the exact tagged commit. macOS remains excluded until the user changes that instruction.

The release checklist and evidence record live in [`docs/release-gates.md`](docs/release-gates.md). A gate may be closed only with its linked evidence; internal scans do not count as independent review, and synthetic benchmarks do not count as representative application evidence.

Initial paired application evidence for vNET's authenticated `GET /v1/networks` control-plane path is published in [`docs/benchmark-results/2026-12-09-vnetd-control-plane/`](docs/benchmark-results/2026-12-09-vnetd-control-plane/). The current Balanced run misses provisional throughput and RSS targets on native Linux and Windows; an isolated Performance-profile comparison is near system throughput on Windows and WSL2 but still misses RSS. This control-plane endpoint is not a representative stateful workload, and the application-performance gate remains open. See the [profile isolation study](docs/benchmark-results/2026-12-09-vnetd-profile-isolation/README.md).

## 19. Future research

Optional LLVM instrumentation, ARM MTE, sensitive allocation domains, memory contracts, allocation visualization, adaptive protection and k18 integration. These are research directions, not commitments or initial release dependencies.

## 20. K18Labs integration

memguard handles memory hardening and diagnostics; vNET handles network isolation; a future process sandbox handles execution permissions; seal handles security and trust; relay handles connectivity; k18 provides an experimental OS foundation. Each component remains independently deployable. Integration must not imply that memguard itself provides process isolation.

An optional vNET integration is maintained in the vNET repository: its `vnet-cli` and `vnet-agent` Cargo features enable Memguard's Rust global allocator for the `vnet`, `vnetd`, and `vnet-agent` processes. The feature is disabled by default and requires the Memguard native shared library at build and runtime. See the [vNET Memguard setup](https://github.com/k18labs/vNET#optional-memguard-allocator). This integration is an engineering option, not a measured security or performance claim.

## 21. MVP acceptance checklist

- [x] Correct allocation, release, alignment and checked arithmetic.
- [x] Thread-safe lifecycle and separate metadata.
- [x] Guarded allocation and bounded quarantine, with profile-dependent coverage documented.
- [x] Basic structured diagnostics and explicit capability reporting.
- [x] C ABI and C++ integration.
- [x] Linux and Windows x86-64 native tests.
- [x] Reproducible microbenchmarks record workload, OS release, CPU model, compiler, architecture, repeated run timings, and documented limits; they are not representative application or allocator-memory comparisons.

## 22. Branding

Use the approved M4 protected-core icon, transparent SVG, 512 by 512 nominal dimensions, 100 by 100 viewBox, #EDEDED strokes and #F87171 nodes. Preserve geometry and colors. The light stroke is intended for dark backgrounds. A separate light-background variant may be designed later.

## 23. Open decisions and limitations

C++20, M4, and Apache-2.0 are selected project decisions. Supported 0.1 operating-system floors are listed in `docs/platform/support-matrix.md`; dependency selection and supply-chain controls are defined in `docs/dependency-policy.md`. Exact profile defaults, the stable ABI contract, and performance targets remain subject to validation. Allocator thresholds still need representative workload tuning. The optional vNET allocator integration is merged to vNET main, but it does not complete the broader K18Labs integration roadmap. The user identified worldwide/all intended markets for legal name clearance and confirmed the application benchmark should use the vNET daemon API on Windows and Linux. Public screening found a [same-name Go memory-security project](https://github.com/awnumar/memguard) and search-indexed MEMGUARD marks, including a [UK listing for electrical protection products](https://www.trademarkelite.com/uk/trademark/trademark-detail/UK00001103166/MEMGUARD), an [Australian registration listing](https://www.trademarkelite.com/australia/trademark/trademark-owner/IXOM%20Operations%20Pty%20Ltd/6587128_7640537/1), and an [Australian government Trade Marks Journal entry for MEMGUARD](https://pericles.ipaustralia.gov.au/ols/epublish/content/journals/trademarks/tm2441p20101014.pdf#page=145). The working product scope, official search starting points, limits, and required evidence are in the [preliminary name-clearance screen](docs/legal/name-clearance-screening.md). WIPO itself recommends national or regional register searches where needed; online searches and journal entries remain screening leads, not a worldwide clearance opinion. Clearance remains open pending a complete search for every intended market, company/name checks, and qualified counsel's documented opinion. Independent security review remains required before production claims. The user has deferred macOS implementation and validation. See the [release gate checklist](docs/release-gates.md) for explicit exit criteria.

