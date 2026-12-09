# DESIGN.md implementation coverage

This checklist records the current implementation against `DESIGN.md`. “Implemented” means the described baseline is present in the current repository; it does not mean the feature has production security assurance. Platform claims are limited to native Linux x86-64 and Windows x86-64 builds and tests.

| DESIGN.md section | Status | Current coverage and remaining work |
|---|---|---|
| 1. Project identity | Partial | C++20, CMake/CTest, Apache-2.0, C ABI, CLI, and public repository are in place. ARM64 development and validation remain open. The user deferred macOS work. |
| 2. Vision and scope | Implemented | Local in-process library with C, C++, and Rust adapters; threat boundaries and non-goals are documented. No service or mandatory telemetry. |
| 3. Language and build architecture | Partial | C++20 static/shared targets, platform adapters, presets, and GCC/Linux and MSVC/Windows CI. The Linux job also runs Clang ASan/UBSan and a CLI check without libdw. |
| 4. Architecture | Partial | Core allocator, metadata, policies, runtime, event storage, reports, CLI, and adapters exist. Offline symbolization runs in the CLI, with optional libdwfl for Linux x86-64 ELF/DWARF and DbgHelp for Windows x86-64 PE/PDB. Neither symbol library is linked into the allocator core. |
| 5. Allocator design | Partial | Slabs, spans, dedicated mappings, alignment, zeroing, realloc preservation, synchronized lifecycle, bounded quarantine, and resource limits are covered. Thresholds remain provisional; thread caches are unavailable and explicitly reported. |
| 6. Runtime protection | Partial | Guarding, redzones, quarantine, metadata checks, secure clearing, budgets, and non-executable mappings are implemented with documented coverage limits. Access-fault notifications are generic suspected-fault notices, not heap-fault classification. |
| 7. Security model | Implemented | Mandatory capability failures, strict optional-feature handling, degradation events, privacy defaults, and in-process threat limits are documented and tested. Independent security review remains a release gate. |
| 8. Protection profiles | Partial | Performance, balanced, hardened, and diagnostic profiles are parsed and exposed. Some requested options, including thread cache, remain unavailable; reported profile coverage is partial. |
| 9. Platform abstraction | Partial | Native virtual memory and tests target Linux and Windows x86-64. macOS work is deferred by the user; Linux/Windows ARM64 and macOS architectures have no native validation. |
| 10. Public API | Partial | C ABI, C++ RAII/allocator, and Rust ownership/global-allocator adapters are implemented. C ABI width and Windows calling convention are pinned and tested. ABI stability is intentionally reserved for v1.0; more C++ standard-library edge cases remain. |
| 11. CLI | Partial | Version, capabilities, doctor, config validation, report inspection/output, offline symbolization with explicit local mappings, benchmark, and explicitly linked launcher commands exist. Launcher support is limited to compatible dynamically linked programs that initialize through the C ABI. |
| 12. Configuration | Implemented | Versioned TOML parsing, profile defaults, bounds, compatibility checks, privacy rejection for unsupported options, and unknown-key rejection are tested. |
| 13. Diagnostics | Partial | Bounded events, loss reporting, allocator counters, reserved virtual memory and overhead estimates, and emergency fault output exist. JSON and SARIF report up to eight raw return addresses and module bases per event. Module-base lookup uses the mappings at dequeue, outside allocator and lifecycle locks. Address reuse can associate a replacement image with a frame. Offline symbolization preserves unresolved frames and omits absolute source paths. Reliable fault classification remains open. |
| 14. Performance and benchmarks | Partial | Isolated workers run deterministic pair, churn, and request-cache workloads across system malloc, memguard, optional locally installed mimalloc/jemalloc APIs, and explicitly mapped Linux Scudo/hardened_malloc libraries. Results include repeated latency/throughput, per-worker process RSS and available memguard counters; CI checks schema and isolation without timing thresholds. No Scudo/hardened_malloc performance data, representative application study, full allocator fragmentation comparison, scaling curves, or target-overhead evidence is claimed. |
| 15. Repository layout | Partial | Core, platform, bindings, tests, examples, configs, schemas, docs, packaging, and workflows are present. The DESIGN.md branding asset is not present. |
| 16. Testing and release gates | Partial | Debug, Release, and Sanitizer suites; deterministic parser/allocation-request fuzz smoke tests; C/C++/Rust integration; package consumer; and Linux/Windows x86-64 CI are covered. ARM64 native validation, independent security review, and release support decisions remain open. The user deferred macOS work. Tag-triggered publication has yet to run. |
| 17. Competitive positioning | Implemented | No unsupported speed or security superiority claims are made. Comparative allocator measurements remain future work under §14. |
| 18. Roadmap | Partial | Offline symbolization is implemented for Linux and Windows x86-64. Platform expansion, complete benchmarking, and release review gates remain unfinished. |
| 19. Future research | Deferred | LLVM instrumentation, MTE, sensitive domains, adaptive protection, and other research items are not part of the current implementation. |
| 20. K18Labs integration | Deferred | Component boundaries are documented; integration with sibling projects is not implemented. |
| 21. MVP acceptance | Implemented | All current MVP checklist items in DESIGN.md are marked complete, with benchmark limitations stated. This does not satisfy all later roadmap or v1.0 release gates. |
| 22. Branding | Deferred | The M4 icon asset is not present. |
| 23. Open decisions | Open | Allocator thresholds, supported OS versions, dependency choices, naming checks, and release/security assurance still require validation. |

## Verified build state

- Local Linux x86-64 CTest passed with GCC Debug and Release (58/58 each) and Clang ASan/UBSan (57/57). The CLI checks without libdw passed (2/2).
- Local Windows x86-64 CTest passed with MSVC Debug and Release (57/57 each), Visual Studio multi-config (57/57), and LLVM-MinGW ASan/UBSan (55/55).
- The default Rust and `global-allocator` test suites passed locally on both platforms.
- Hosted Linux x86-64 and Windows x86-64 CI passed for `7630590`, including C, C++, Rust, and package-consumer coverage. The CodeQL analyses also passed for that commit. Independent security review remains a release gate.
- The Windows ABI fixture compiles with `/Gz` and `/Zc:enumTypes` to check the fixed-width public types and explicit cdecl declarations.
- The deterministic configuration and allocation-request fuzz smoke tests run as part of CTest; these are bounded smoke tests, not coverage-guided fuzzing campaigns.
