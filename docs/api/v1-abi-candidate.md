# Proposed v1.0 C ABI contract

**Status:** candidate inventory for review; not a stable ABI baseline. The current `0.1.0` API remains pre-stable. This document does not freeze its declarations or authorize a `1.0.0` release.

**Source inspected:** `include/memguard/memguard.h` at repository revision `05f015243a8b249a612aa198dc123cd96d79390b`.

## Boundary

The proposed stable binary boundary is the exported C interface of `memguard::shared`. The public header uses `MG_API` for export visibility and `MG_CALL` for the calling convention. Windows callers use `__cdecl`, including callers compiled with `/Gz` or `/Gr`. Linux uses the platform C calling convention. `size_t` follows the target platform ABI; public statuses, profiles, and statistics use fixed-width `int32_t` and `uint64_t` types. The C++ adapter and static `memguard::core` library do not have a cross-compiler binary ABI promise.

Opaque handles are created and destroyed by Memguard. Allocations are released only through the same active Memguard runtime. No public struct layout is exposed.

## Exported function inventory

This inventory mirrors the current pre-stable declaration snapshot. v1.0 must regenerate and review it from the exact release package.

```c
mg_config_t * MG_CALL mg_config_create(void);
void MG_CALL mg_config_destroy(mg_config_t *config);
mg_status_t MG_CALL mg_config_set_profile(mg_config_t *config, mg_profile_t profile);
mg_status_t MG_CALL mg_config_load_toml(mg_config_t *config, const char *toml);
mg_stats_t * MG_CALL mg_stats_create(void);
void MG_CALL mg_stats_destroy(mg_stats_t *stats);
uint64_t MG_CALL mg_stats_live_allocations(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_live_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_peak_live_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_failed_allocations(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_quarantined_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_guarded_allocations(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_dropped_events(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_small_slab_count(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_medium_span_leases(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_span_free_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_span_largest_free_range_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_span_fragmented_free_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_reserved_virtual_bytes(const mg_stats_t *stats);
uint64_t MG_CALL mg_stats_reserved_overhead_and_free_estimate_bytes(const mg_stats_t *stats);
mg_status_t MG_CALL mg_initialize(const mg_config_t *config);
mg_status_t MG_CALL mg_shutdown(void);
void * MG_CALL mg_malloc(size_t size);
void * MG_CALL mg_calloc(size_t count, size_t size);
void * MG_CALL mg_realloc(void *ptr, size_t size);
void MG_CALL mg_free(void *ptr);
void * MG_CALL mg_aligned_alloc(size_t alignment, size_t size);
mg_status_t MG_CALL mg_last_error(void);
mg_status_t MG_CALL mg_get_stats(mg_stats_t *stats);
mg_status_t MG_CALL mg_validate_heap(void);
mg_status_t MG_CALL mg_flush_reports(void);
```

## Numeric values

The current pre-stable values are:

| Type | Name | Value |
|---|---|---:|
| `mg_status_t` | `MG_STATUS_OK` | 0 |
| | `MG_STATUS_INVALID_ARGUMENT` | 1 |
| | `MG_STATUS_NOT_INITIALIZED` | 2 |
| | `MG_STATUS_ALREADY_INITIALIZED` | 3 |
| | `MG_STATUS_OUT_OF_MEMORY` | 4 |
| | `MG_STATUS_LIMIT_EXCEEDED` | 5 |
| | `MG_STATUS_INVALID_POINTER` | 6 |
| | `MG_STATUS_DOUBLE_FREE` | 7 |
| | `MG_STATUS_REDZONE_CORRUPTION` | 8 |
| | `MG_STATUS_METADATA_CORRUPTION` | 9 |
| | `MG_STATUS_RESOURCE_FAILURE` | 10 |
| | `MG_STATUS_BUSY` | 11 |
| | `MG_STATUS_IO_ERROR` | 12 |
| | `MG_STATUS_PARSE_ERROR` | 13 |
| `mg_profile_t` | `MG_PROFILE_PERFORMANCE` | 0 |
| | `MG_PROFILE_BALANCED` | 1 |
| | `MG_PROFILE_HARDENED` | 2 |
| | `MG_PROFILE_DIAGNOSTIC` | 3 |

For v1.x, existing numeric values must remain unchanged; additions may use new values. Removing or repurposing a value is an incompatible major-version change.

## Ownership and behavior contract

- `mg_config_create` and `mg_stats_create` return caller-owned opaque handles; destroy each with its matching destroy function. Destroying a null handle is allowed. Operations requiring a handle reject null.
- `mg_initialize` copies the config snapshot. The runtime is process-global and may be initialized once at a time. `mg_shutdown` reports busy while allocations remain live or report flushing is active.
- `mg_malloc(0)` and zero-sized `mg_calloc` fail. `mg_calloc` checks multiplication overflow and zeroes successful storage.
- `mg_realloc(NULL, n)` allocates for nonzero `n`; `mg_realloc(NULL, 0)` fails. `mg_realloc(p, 0)` releases and returns null with success. A failed nonzero resize preserves the original pointer and contents.
- `mg_aligned_alloc` requires power-of-two alignment at least `sizeof(void*)`, and the requested size must be a multiple of alignment.
- Release each allocation using `mg_free` while its originating Memguard runtime is active. `mg_free(NULL)` is a no-op.
- `mg_last_error` reports the calling thread's most recent C API status. Functions must not unwind a C++ exception across the C ABI.
- Invalid free, retained double free, redzone corruption, and metadata corruption are fatal conditions. Double-free detection is limited to the period before the address is reused.
- Configuration handles and statistics handles must not be mutated or destroyed concurrently with use. Allocation and lifecycle operations are thread safe under the documented runtime contract.
- Report flush is bounded by configuration, writes JSON or SARIF according to configuration, and may return I/O failure without replacing the prior complete report.

The detailed development behavior is documented in [`c-abi.md`](c-abi.md). Any v1 wording must be reconciled with the selected release configuration and tests.

## v1.0 baseline creation checklist

- [ ] Review and approve the symbol list, numeric values, ownership, calling convention, and behavior above against the selected v1 candidate.
- [ ] Build C and C++ shared-library consumers on each supported Linux and Windows target; verify exact exports and non-default Windows caller conventions.
- [ ] Run API behavior and package-consumer tests on the exact release candidate.
- [ ] Generate the ABI baseline from the exact release package, record its package digest and tool version, and publish its stable-major identifier.
- [ ] Retain the baseline and comparison output with the release validation record. Later 1.x candidates compare to this published baseline.

Until those steps are completed, the stable ABI gate remains open.
