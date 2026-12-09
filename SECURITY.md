# Security policy

This repository follows the [K18Labs organization security policy](https://github.com/k18labs/.github/blob/main/SECURITY.md). The project-specific notes below supplement that shared reporting and disclosure policy.

## Scope

memguard is an in-process heap hardening aid for accidental memory errors and supported heap-corruption cases. It is not a process sandbox, a complete memory-safety system, or a boundary against code already executing inside the process.

Native Linux and Windows x86-64 and ARM64 builds and tests run in hosted CI. Offline DWARF/PDB symbolization runs on both architectures when the Linux CLI is built with elfutils `libdw`/`libelf`; macOS development and CI are deferred. Unguarded requests through 2 KiB with alignment through 64 bytes use fixed-capacity 64 KiB slabs. Unguarded requests above 2 KiB through a 64 KiB reservation with alignment through 4 KiB use fixed-capacity 1 MiB spans. Guarded, larger, and more highly aligned requests use dedicated virtual-memory mappings. These thresholds are provisional; reservation/commit failure injection covers allocator fallback paths, while broader resource-exhaustion testing remains in progress.

Guard pages, checked redzones, secure clearing, and bounded quarantine are implemented with profile-dependent coverage. `runtime.strict = true` makes initialization fail if an explicitly requested optional feature is unavailable, including the requested thread cache (which is not implemented). With `strict = false`, initialization continues and records `PROTECTION_DEGRADED`; mandatory virtual-memory capability failures always reject initialization. Automatically enabled fault notifications are optional and a failed install is reported as degraded coverage in either strict mode. Unknown or unsupported configuration keys are rejected regardless of strict mode. When installed, Linux SIGSEGV and Windows access-violation handlers write fixed emergency notices to stderr. They classify a fault as confirmed only when its address falls inside a registered inaccessible guard page or a fully inaccessible dedicated quarantine mapping. This confirms the accessed address belongs to memguard-protected space; it does not prove the cause was an overflow or stale pointer. Other faults produce a suspected notice. These notices are not persisted structured reports. The bounded registry uses lock-free atomic fields; a read that overlaps an update falls back to suspected without retrying. Handlers do not take allocator locks, allocate memory, capture stacks, or run normal event emission, and they chain normal OS fault handling. Shutdown restores the prior Linux signal action or removes memguard's Windows vectored handler, and a handler installed later by the host is left alone. The sanitizer preset disables memguard's process-wide fault notification so AddressSanitizer can retain its own signal handling and diagnostics. When configured, ordinary diagnostic events can include up to eight raw return addresses using `stack_traces = "sampled"` or `"all"`. JSON and SARIF reports also include the corresponding module bases. The `memguard symbolize` command can resolve function names and source lines from explicitly mapped local symbol files and writes a separate JSON result with source basenames. Reports containing captured frames expose process addresses, which can reveal address-layout information; turn stack capture off when that is not appropriate. Fault handlers do not capture stack traces. The runtime uses a global allocator lock and does not implement the optional thread cache.

## Reporting a security issue

Please use GitHub's private vulnerability reporting for `k18labs/memguard`. Include the affected commit, operating system/compiler, configuration profile, a minimal reproduction, and any relevant crash or diagnostic output. Do not include application memory contents, credentials, or private paths unless required to reproduce the issue.

Security reports are reviewed as time permits. Do not treat this early-development repository as a production security control.

## Security behavior

- Configuration is validated before allocator initialization; unknown schema fields are rejected.
- Allocation metadata and diagnostic event storage have fixed capacities.
- JSON and SARIF reports are byte bounded and omit memory contents, environment variables, and absolute paths.
- Invalid frees, tracked double frees, and redzone corruption are reported. `mg_free` terminates for those critical cases; `mg_validate_heap` terminates on detected redzone or metadata corruption. `mg_realloc` returns null with `MG_STATUS_DOUBLE_FREE` when a released pointer is still tracked.
- Optional protection degradation is reported. Stack capture is configurable and bounded. Offline symbol lookup runs in the CLI, outside allocation and fault paths.
- A process with arbitrary code execution can interfere with an in-process allocator.
