# C ABI contract (development)

The public C header is [`include/memguard/memguard.h`](../../include/memguard/memguard.h). ABI stability begins at v1.0; the current 0.1 API may change. See the [ABI and API versioning policy](abi-policy.md) for the stable C binary boundary and release checks.

The shared library exports only the `MG_API`-annotated C functions. C++ implementation symbols are hidden on ELF platforms, and Windows exports are explicit rather than generated from every object symbol. Header-only C++ adapters use this C surface.

## Ownership and initialization

`mg_config_create` and `mg_stats_create` return opaque handles. Destroy handles with their matching `*_destroy` functions. Initialize the process-global runtime once with `mg_initialize`; calls to initialize a second runtime return `MG_STATUS_ALREADY_INITIALIZED`. Configuration is copied at initialization and is not changed while the runtime is active.

Configuration calls build a complete snapshot rather than layering fields. A new config starts with balanced defaults. `mg_config_set_profile` replaces the snapshot with that profile's defaults; `mg_config_load_toml` replaces it with profile defaults plus values from the supplied TOML. TOML input is limited to 64 KiB; a larger NUL-terminated string returns `MG_STATUS_LIMIT_EXCEEDED` after a bounded scan. Therefore, the last successful configuration call wins. Within TOML, profile defaults are applied first and explicit file values override them. There are no per-field API setters yet.

`mg_shutdown` returns `MG_STATUS_BUSY` while allocations remain live or a report flush is in progress. Retrying after the allocations are released and the flush has finished lets shutdown flush the quarantine and end the runtime. A second `mg_flush_reports` returns `MG_STATUS_BUSY` while a flush is active. A flush that starts after shutdown returns `MG_STATUS_NOT_INITIALIZED`. Allocator operations and ownership transitions are thread safe. A configuration or statistics handle must not be mutated/destroyed concurrently with use.

`mg_initialize(NULL)` uses `MEMGUARD_CONFIG` to load and validate a schema-v1 TOML file, or `MEMGUARD_PROFILE` to select one profile. Setting both is rejected. An explicit config handle takes precedence over these environment settings. The `memguard run` launcher supplies one variable only after verifying a dynamic dependency on the memguard shared library; the application must call `mg_initialize(NULL)` to use it.

With `runtime.strict = true`, initialization fails with `MG_STATUS_RESOURCE_FAILURE` if an explicitly requested optional feature is unavailable, including stack capture when `stack_traces` is not `off`. With `strict = false`, unavailable requested stack capture records `PROTECTION_DEGRADED` and initialization continues with frames unavailable. The thread cache is supported when the performance profile is selected and secure clearing is disabled. It retains at most eight slab tokens per lane across eight lanes per shard, and each cached block is at most 2 KiB. Cache entries remain in fixed shard-owned lanes after a thread exits and are drained at successful shutdown. Medium spans, guarded/protected allocations, and realloc's serialized path do not use the cache. In non-strict mode, requesting the cache with an incompatible profile or secure clearing records `PROTECTION_DEGRADED` and continues without caching. Automatically enabled fault notifications are optional; installation failures are reported with `PROTECTION_DEGRADED` and startup continues in either mode. Mandatory virtual-memory capabilities always cause initialization failure when unavailable. Unknown and unsupported TOML keys are rejected in either mode.

## Allocation semantics

- `mg_malloc(0)` and zero-sized `mg_calloc` requests fail with `MG_STATUS_INVALID_ARGUMENT`.
- `mg_calloc` checks multiplication overflow and zero-initializes successful allocations.
- `mg_realloc(NULL, n)` acts as allocation for nonzero `n`; `mg_realloc(NULL, 0)` returns null with `MG_STATUS_INVALID_ARGUMENT`. `mg_realloc(p, 0)` releases `p` and returns null with `MG_STATUS_OK`. A failed nonzero resize preserves the original allocation and contents.
- `mg_realloc` on a pointer whose released lifecycle record is still retained terminates the process as a confirmed double free. Detection ends if that address has been reused for a later allocation.
- `mg_aligned_alloc` requires a power-of-two alignment at least `sizeof(void*)`, and `size` must be a multiple of the requested alignment.
- Release every allocation with `mg_free` from the same active memguard runtime.
- Invalid free, double free, redzone corruption, and metadata corruption terminate the process after recording the C API status where possible.
- Before terminating for these confirmed critical errors, the runtime writes a fixed `MEMGUARD_FATAL` event name directly to standard error using a bounded OS write. The reporting helper itself does not allocate, acquire locks, capture symbols, or persist a full report; the bounded event buffer remains available to ordinary report processing when execution can continue.

`mg_last_error` is thread local. It describes the most recent C API call on that thread. Null config/statistics handles are rejected by operations that require them; destroying a null handle is allowed.

`mg_stats_small_slab_count` reports active small-object slab mappings. `mg_stats_medium_span_leases` reports medium span blocks that are allocated or retained in quarantine. Slabs use fixed 64 KiB regions for unguarded requests through 2 KiB with alignment through 64 bytes. Spans use 1 MiB regions for unguarded requests above 2 KiB through a 64 KiB reservation with alignment through 4 KiB. These thresholds are provisional; guarded and other requests use dedicated mappings.

`mg_stats_span_free_bytes`, `mg_stats_span_largest_free_range_bytes`, and `mg_stats_span_fragmented_free_bytes` report available free ranges in committed medium span arenas. Fragmented free bytes equal total free bytes minus the largest single free range. These values exclude small slabs, retained quarantined ranges, and dedicated mappings; they are a span-pool indicator, not a process-wide fragmentation or RSS measurement.

JSON and SARIF reports include an `allocator_statistics` snapshot with live allocation counts and bytes, peak live bytes, failed allocations, quarantine bytes, guarded allocation count, and the span free-range estimates. The snapshot is collected while report flushing is serialized against lifecycle changes. Report byte limits still apply to the counters and events together.

When `stack_traces` is `sampled` or `all`, selected events include up to eight raw process return addresses in a `stack_trace` array. `sampled` captures allocation events at a deterministic 1-in-64 interval; critical events are also captured. Set `stack_traces = "off"` to omit addresses. The report's `diagnostics.stack_trace_available` flag is true only when included events contain frames. The parallel `stack_module_bases` array records the module base of each frame, or `"0x0"` when the module is unknown. Raw addresses and module bases expose process address-layout information. Older schema-v1 reports may omit the module-base array. The consumer records bases from current process mappings after dequeuing. A newly loaded image may reuse an earlier image’s address range, so the recorded base can belong to that replacement image.

## Reports

`mg_flush_reports` writes `memguard-report.json` or `memguard-report.sarif` under the configured output directory. Report writes are bounded by `max_report_bytes` and use a temporary file in the same directory followed by an atomic replacement, so readers see either the previous complete report or the replacement. Temporary files are removed after failed writes. On Linux, the file is synced before rename, but the containing directory is not synced; success does not promise survival of sudden power loss. Events drained by a failed report write are counted as lost and included in the next successful report's loss fields.

On Windows, the replacement file inherits the output directory's access-control list. A custom per-file ACL on an older report is not preserved when that file is atomically replaced.

The CLI `memguard report --format json|sarif [--config FILE]` reads the matching persisted artifact from the configuration's `diagnostics.output` directory: `memguard-report.json` for JSON or `memguard-report.sarif` for SARIF. It prints that artifact to standard output. `--config FILE` uses the same schema-v1 parser as `config validate`; without it, balanced defaults select `./memguard-reports`. Input reads stop at the smaller of the configured `max_report_bytes` and the CLI's hard 1 MiB cap. A missing format-matched artifact and an artifact over either limit produce clear errors. This command does not initialize a runtime or create a new report.

The offline CLI command `memguard symbolize REPORT [--module-base 0xBASE=IMAGE ...] [--output FILE]` reads either report format. It preserves raw return addresses and offsets and uses the preceding byte, when it is in the same module, to resolve the call site. It writes per-frame resolutions in a separate JSON result of at most 1 MiB. If an older report lacks module bases, omit mappings to list unresolved frames. Missing images and symbols also leave frames unresolved. `--output` uses the atomic replacement mechanism above and requires a destination separate from the source report. The default output is stdout.

Linux x86-64 and AArch64 symbol lookup uses ELF/DWARF through libdwfl when `libdw` 0.171 or later and `libelf` are available through pkg-config. Windows x86-64 and ARM64 use the Windows SDK's DbgHelp with an explicit PDB or the matching PDB adjacent to an explicitly mapped PE image. These dependencies are linked only into the CLI and its symbol tests. Linux CLI binaries built with symbolization enabled require the elfutils `libdw` and `libelf` runtime libraries. File lookup is local, and source locations use basenames. Report consumers collect module bases outside the allocator lock. Symbol lookup never runs in the allocator or fault notification path.

Schema v1 currently rejects privacy options that request memory contents, environment values, or absolute paths. Reports always omit those data until a reviewed source and serialization path are implemented.

The runtime is currently process global and only one configuration can be active at a time. See the README and DESIGN.md for the protection coverage that is still in development.

With `allocation_tracking = false`, routine `ALLOC`, `FREE`, `REALLOC`, and outstanding-allocation events are omitted. The metadata needed to validate ownership and safely release allocations remains active; invalid-operation and protection events are still reported.

The Rust crate's `global-allocator` feature optionally exports `MemguardGlobal`; it does not install a process global allocator automatically. Blocks carry inline allocator provenance. Allocations made while the runtime is inactive use Rust `System`, while allocations made with an active runtime use memguard. Deallocation and realloc follow the recorded owner, so pre-start system blocks remain safe to release after startup. A runtime shutdown returns `Busy` while memguard-backed Rust allocations remain and can be retried after they are released. The feature supports zero-sized and over-aligned layouts with per-block header and alignment overhead.
# ABI representation

`mg_status_t` and `mg_profile_t` use signed 32-bit integer representations, with named integer constants for their values. This keeps their layout stable when consumers use compiler options that change enum size. Every exported function uses the C calling convention; on Windows the header marks it explicitly as `__cdecl`, even if the caller compiles with `/Gz` or `/Gr`.
