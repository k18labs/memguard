# Security policy

This repository follows the [K18Labs organization security policy](https://github.com/k18labs/.github/blob/main/SECURITY.md). The project-specific notes below supplement that shared reporting and disclosure policy.

## Scope

memguard is an in-process heap hardening aid for accidental memory errors and supported heap-corruption cases. It is not a process sandbox, a complete memory-safety system, or a boundary against code already executing inside the process.

Native Linux and Windows x86-64 and ARM64 builds and tests run in hosted CI. Offline DWARF/PDB symbolization runs on both architectures when the Linux CLI is built with elfutils `libdw`/`libelf`; macOS development and CI are deferred. Unguarded requests through 2 KiB with alignment through 64 bytes use fixed-capacity 64 KiB slabs. Unguarded requests through 128 KiB with alignment through 4 KiB may use fixed-capacity 1 MiB spans in the sharded performance path; the serialized general path has a 64 KiB span threshold. Guarded, larger, and more highly aligned requests use dedicated virtual-memory mappings. These thresholds are provisional; reserve/commit failure injection covers allocator fallback paths, while broader host memory-pressure testing remains in progress.

Guard pages, checked redzones, secure clearing, and bounded quarantine are implemented with profile-dependent coverage. The optional thread cache is available for eligible slab requests in the performance profile when secure clearing is disabled; unsupported requests use the regular path. With `runtime.strict = true`, initialization fails if an explicitly requested optional feature cannot be used. With `strict = false`, initialization continues and records `PROTECTION_DEGRADED`; mandatory virtual-memory capability failures always reject initialization. Unknown or unsupported configuration keys are rejected regardless of strict mode. Linux SIGSEGV and Windows access-violation handlers write fixed emergency notices to stderr and chain normal OS handling. They classify an address inside a registered inaccessible guard page or fully inaccessible dedicated quarantine mapping as a confirmed access to protected memory; that does not prove the cause was an overflow or stale pointer. Other faults are marked suspected. Notices are not persisted structured reports. The bounded registry uses lock-free atomic fields; a read overlapping an update falls back to suspected without retrying. Handlers do not take allocator locks, allocate memory, capture stacks, or run normal event emission. Shutdown restores the prior Linux signal action or removes memguard's Windows vectored handler, and a handler installed later by the host is left alone. The sanitizer preset disables memguard's process-wide fault notification so AddressSanitizer can retain its own signal handling and diagnostics. Ordinary diagnostic events can include up to eight raw return addresses using `stack_traces = "sampled"` or "all"; JSON and SARIF reports include module bases. The `memguard symbolize` command resolves function names and source lines offline from explicitly mapped local symbol files and writes a separate JSON result with source basenames. Reports containing captured frames expose process addresses; turn stack capture off when that is not appropriate. Fault handlers do not capture stack traces. The performance profile uses sharded allocator locks and eligible slab requests can reuse blocks through the bounded thread cache.

## Reporting a security issue

Please use GitHub's private vulnerability reporting for `k18labs/memguard`. Include the affected commit, operating system/compiler, configuration profile, a minimal reproduction, and any relevant crash or diagnostic output. Do not include application memory contents, credentials, or private paths unless required to reproduce the issue.

Security reports are reviewed as time permits. Do not treat this early-development repository as a production security control.

## Security behavior

- Configuration is validated before allocator initialization; unknown schema fields are rejected.
- Allocation metadata and diagnostic event storage have fixed capacities.
- JSON and SARIF reports are byte bounded and omit memory contents, environment variables, and absolute paths.
- Invalid frees, tracked double frees, and redzone corruption are reported. `mg_free` and `mg_realloc` terminate for critical invalid-pointer, double-free, redzone, or metadata-corruption conditions. `mg_validate_heap` terminates on detected redzone or metadata corruption.
- Optional protection degradation is reported. Stack capture is configurable and bounded. Offline symbol lookup runs in the CLI, outside allocation and fault paths.
- A process with arbitrary code execution can interfere with an in-process allocator.
