# memguard

Cross-platform heap hardening, allocation management, and runtime diagnostics for native applications.

> **Status:** early development. The current code includes checked arithmetic, Windows/Linux virtual-memory primitives, bounded ownership metadata and diagnostic event storage, schema-v1 configuration validation, a C ABI, bounded JSON/SARIF reports, optional bounded raw stack-frame capture, emergency critical-error output, and an explicitly linked application launcher. Unguarded allocations up to 2 KiB with alignment up to 64 bytes use fixed-capacity 64 KiB slabs. Unguarded requests above 2 KiB with alignment up to 4 KiB and reservation needs through 64 KiB use fixed-capacity 1 MiB spans. Guarded, larger, and more highly aligned requests use dedicated virtual-memory mappings. Linked applications persist reports through `mg_flush_reports`; `memguard report` reads the requested persisted JSON or SARIF artifact. Linux and Windows fault handlers write fixed emergency notices to stderr and then chain normal OS handling. They report a confirmed protected-address access only for registered inaccessible guard pages or fully inaccessible dedicated quarantine mappings; other faults remain suspected. These notices are not persisted structured reports and do not establish the cause of a fault. The CLI can resolve captured stack frames against local debug information on Linux and Windows x86-64 and ARM64 builds. Linux symbolization is enabled when elfutils libdw/libelf are present at build time and requires them at runtime. Native Linux and Windows x86-64 and ARM64 CI validate each backend. Pool thresholds are provisional and have not been empirically tuned. Protection coverage depends on the selected policy and platform capabilities. The release workflow builds distinct Linux/Windows x86-64 and ARM64 archives with per-platform CycloneDX SBOMs and signed attestations. macOS development and CI are deferred. The tag-triggered publish path has not yet run.

## Design

See [DESIGN.md](DESIGN.md) for the architecture, API goals, protection model, supported-platform plan, and release gates.

See [the implementation coverage checklist](docs/design-coverage.md) for the current status of each DESIGN.md section and remaining release gates.

See [SECURITY.md](SECURITY.md), [the C ABI contract](docs/api/c-abi.md), [the C++ adapter contract](docs/api/cpp.md), and [CONTRIBUTING.md](CONTRIBUTING.md) for current limitations and development guidance.

## Build

Requirements: CMake 3.25 or newer, Ninja, and a C++20 compiler.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The static library target is `memguard::core`; the shared library is also built by default. CMake presets are provided for debug, release, sanitizer, fuzz, and benchmark builds. Coverage-guided fuzzing requires Linux and Clang libFuzzer; see [docs/fuzzing.md](docs/fuzzing.md). Install the package with `cmake --install out/build/debug --prefix out/install`. Then configure a consumer with `-DCMAKE_PREFIX_PATH=out/install`; `find_package(memguard CONFIG REQUIRED)` provides `memguard::core` and `memguard::shared`.

CMake builds runnable C ABI and C++ RAII examples by default as `memguard_c_example` and `memguard_cpp_example`. Disable them with `-DMEMGUARD_BUILD_EXAMPLES=OFF` when only the library or CLI is needed.

## Current CLI

The CLI supports `memguard version`, `memguard capabilities`, `memguard doctor`, `memguard config validate FILE`, `memguard inspect REPORT`, `memguard symbolize REPORT [--module-base 0xBASE=IMAGE ...] [--output FILE]`, `memguard report --format json|sarif [--config FILE]`, `memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn|request-cache|route-index|fragmentation] [--allocator NAME ...] [--allocator-library NAME=PATH ...]`, and `memguard run [--profile PROFILE|--config FILE] -- PROGRAM [ARGS...]`. `report` prints the matching persisted artifact (`memguard-report.json` or `memguard-report.sarif`) from `diagnostics.output`; it does not generate a new report. The CLI reads at most the configured `max_report_bytes` and 1 MiB. `run` accepts applications that dynamically link the memguard shared library. The application must call `mg_initialize(NULL)` to load the selected environment profile/configuration and use the C ABI; static-only and unlinked executables are rejected. The launcher passes through the child exit code and returns distinct nonzero codes for argument, config, unsupported-linkage, and process-launch errors. Reports include allocator counters, span-pool free-space estimates, reserved virtual bytes, a reserved overhead/free-space estimate, and raw stack-frame addresses when configured. Reserved virtual bytes count retained slab and span arenas plus currently allocated or quarantined dedicated mappings; they do not measure resident physical memory. The estimate subtracts live requested payload and quarantined backing from reserved address space, so it also includes alignment slack, redzones, guards, and other allocator overhead rather than measuring pure fragmentation. Report inspection reads schema-v1 JSON and memguard SARIF 2.1.0 summaries locally and rejects reports larger than 1 MiB. The benchmark CLI supports `pair`, `churn`, `request-cache`, `route-index`, and `fragmentation` workloads. Pair and churn use a deterministic 16-byte to 64-KiB allocation mix; route-index builds a 512-entry synthetic route/configuration table and performs lookup/update requests; fragmentation keeps half of 512 medium allocations live while probing freed slots. Hosted native studies compare available allocator backends and record repeated throughput, sampled latency, host/compiler details, process peak RSS, and memguard allocator counters. The route-index scenario is synthetic, not an external application benchmark. Fragmentation counters are internal to memguard's span pool; other allocator counter fields are unavailable, and process RSS is not a fragmentation measure. See the [route-index results](docs/benchmark-results/2026-12-09-ci-48287839066/README.md) and [fragmentation results](docs/benchmark-results/2026-12-09-ci-48290769235/README.md). Current comparisons do not establish the provisional overhead or memory goals in `DESIGN.md`. `doctor` checks the current Windows/Linux virtual-memory adapter; it does not claim to validate allocator protections. The C API is declared in `memguard/memguard.h`; the C++ adapter and runtime contract are in [docs/api/cpp.md](docs/api/cpp.md).

The Rust wrapper is in `bindings/rust`. Build the shared library with CMake, then set `RUSTFLAGS` to include its import/library directory and add its runtime directory to `PATH` on Windows or `LD_LIBRARY_PATH` on Linux before running Cargo. An optional `global-allocator` Cargo feature exports `MemguardGlobal` for use with Rust's `#[global_allocator]`: it uses `System` before and after runtime initialization and tracks each block's allocator so deallocation and reallocation use the original owner. Keep the `Runtime` alive while memguard-backed Rust allocations exist; `close()` returns `BUSY` until they are released, and can then be retried. The feature adds per-allocation header and alignment overhead. Both language wrappers require explicit `close()` when callers need to observe shutdown errors; their destructors make a best-effort shutdown, and a `BUSY` result remains available through the C API for retry after external allocations are freed.
### Benchmark comparisons

`memguard benchmark` supports the `pair`, `churn`, `request-cache`, `route-index`, and `fragmentation` workloads. Route-index builds a deterministic route/config index and performs lookup/update requests; fragmentation frees alternating blocks from a medium-allocation population and measures subsequent probes. Both are synthetic workloads. Select one or more allocators with repeated `--allocator NAME`; without this option it compares `system_malloc` and `memguard`. `memguard benchmark --list-allocators` shows built-in and optional direct-API adapters. Mimalloc and jemalloc adapters are disabled by default; enable them at configure time with `-DMEMGUARD_BENCH_ENABLE_OPTIONAL_ALLOCATORS=ON` when their local development packages are installed.

On Linux, compare Scudo or hardened_malloc only when you have a compatible local shared library. For example, replace the placeholder path with the actual file installed on your machine: `memguard benchmark --allocator scudo --allocator-library scudo=/path/to/local/libscudo.so`. The selected library is preloaded into only that allocator's worker process. The path is not written to result JSON, which remains schema v1 and is capped at 1 MiB. CI uses a small preload fixture to verify loading and isolation; the hosted Linux study includes Scudo when its shared runtime is available. Benchmark results are exploratory measurements, not proof of the provisional overhead or memory goals in `DESIGN.md`. Route-index is synthetic, not an external representative application. Fragmentation counters are comparable only within memguard; equivalent internal counters for other allocators, equal-protection comparisons, scaling curves, and target-overhead evidence remain open.

### Offline stack symbolization

```sh
memguard symbolize memguard-report.json --module-base 0xBASE=IMAGE --output symbols.json
```

Replace `0xBASE` with a nonzero value from the report’s `stack_module_bases` array and `IMAGE` with the local symbol image for that module. Repeat `--module-base` for other modules. Each supplied base must occur in the report and can be mapped only once. The command accepts schema-v1 JSON and memguard SARIF 2.1.0 reports. It preserves a frame as `unresolved` when its base is unknown, its image or symbols are missing, or its module has no mapping. Older reports without module bases can be read with `memguard symbolize REPORT` and produce unresolved frames.

When stack capture is enabled, JSON and SARIF reports include up to eight raw return addresses and their corresponding module bases per event. The consumer resolves bases after dequeuing the event, outside the allocator and lifecycle locks. Events store no capture-time image identity, so a replacement image can be associated with a frame if it reuses the address range before dequeue.

The result is a separate JSON document containing raw return addresses, module bases, known relative offsets, resolution status, and available function names, source basenames, and line numbers. Lookup uses the call site inside the mapped module. Input and output are each limited to 1 MiB. The default destination is stdout. `--output` atomically writes a separate file and rejects a destination that refers to the source report.

- **Linux x86-64/AArch64:** Map an ELF executable or shared library with DWARF data, or explicitly map its separate debug ELF. This backend is enabled when CMake finds elfutils `libdw` 0.171 or later and `libelf` through pkg-config. On Debian and Ubuntu these are provided by `libdw-dev` and its dependencies. A build without them still reads reports and lists raw frames, and reports symbol lookup as unavailable.
- **Windows x86-64/ARM64:** Map a PDB directly, or map a PE executable or DLL with a matching adjacent PDB. DbgHelp is supplied by the Windows SDK.

Symbol lookup runs only in the CLI against local files. The allocator core builds independently of the CLI symbol libraries, and allocation, enforcement, and emergency fault handling run without module or symbol lookup. Run `memguard capabilities` to see the backend in your build.

## Platform scope

Native Linux and Windows x86-64 and ARM64 implementations have passed their hosted build and test jobs. See the [platform support matrix](docs/platform/support-matrix.md) for the exact runner images validated; minimum versions older than those images are not yet claimed. Offline symbolization is available on Linux x86-64/AArch64 and Windows x86-64/ARM64. macOS development and CI are deferred.

## Security scope

memguard is an early in-process heap hardening implementation. It is not a process sandbox and does not provide universal memory safety. A source-only Codex Security review of the allocator, configuration, fault handling, reports, symbolization, and language bindings found no reportable findings in its reviewed scope; it did not execute the program, review macOS, or fetch the linked organization policy. This does not replace an independent release audit. Hosted allocator and synthetic workload results are published in [the benchmark reports](docs/design-coverage.md#14-performance-and-benchmarks); they do not make a production performance claim.

When OS fault notifications are available, memguard writes a fixed emergency stderr notice. It can identify an access only when the fault address falls in a registered inaccessible guard page or a fully inaccessible dedicated quarantine mapping. This confirms access to memguard-protected address space, not whether the cause was an overflow, stale pointer, or other programming error. Other access violations remain suspected faults. The notice is not a persisted structured report. The handler uses a bounded atomic registry, avoids allocator locks and stack capture, and chains normal OS fault handling.

## Releases

Version tags trigger native Linux and Windows x86-64 and ARM64 Release builds, Rust dependency auditing, CycloneDX SBOM generation, and signed GitHub provenance attestations for the published archives. `workflow_dispatch` builds and attests the same platform packages without publishing a release. See [docs/RELEASING.md](docs/RELEASING.md) for package contents and verification commands. Attestations verify build provenance; they are not platform code signatures. Tag-triggered publication has yet to run.

## License

memguard is licensed under the Apache License, Version 2.0. See [LICENSE](LICENSE).
