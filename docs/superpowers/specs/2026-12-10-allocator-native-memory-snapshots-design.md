# Allocator-Native Memory Snapshot Design

## Intent

Improve the §14 fragmentation comparison by collecting native allocator-wide memory snapshots at the staged-hole point, when 256 of 512 deterministic allocations remain live. This adds allocator-owned evidence beyond process RSS and per-allocation usable-size slack.

## Goals

- Preserve process RSS, Memguard span counters, and payload-capacity slack as distinct measurements.
- Add optional native snapshot APIs for benchmark adapters when the linked allocator exposes them.
- Label each metric by backend and preserve missing/unsupported stats as `null`.
- Keep all benchmark dependencies optional and confined to the CLI/worker.
- Continue using identical deterministic workloads and isolated child processes.

## Non-goals

- Claim that mimalloc, jemalloc, Scudo, hardened_malloc, system malloc, and Memguard report equivalent fragmentation metrics.
- Enable allocator statistics in a backend whose build disables them.
- Change allocator runtime behavior, protection profiles, or macOS support.

## Approach

Add a separate, fixed-width, backend-tagged native snapshot to the worker protocol; do not extend `AllocatorMemoryStats`, whose fields are Memguard-specific. The record carries a backend identifier, a per-field availability mask, and fixed-width value slots. The backend identifier determines the meaning of each slot, and JSON names remain allocator-specific.

For mimalloc v3, use the matching `mimalloc-stats.h` and the documented `mi_theap_get_default` / `mi_theap_stats_get` APIs to snapshot the benchmark worker's own thread heap. Emit documented `malloc_normal.current`, `malloc_huge.current`, `reserved.current`, and `committed.current` values as allocator-named JSON fields. Do not infer API availability from the header alone: absent runtime symbols or a stats structure version/size mismatch leaves the snapshot unavailable without failing allocator initialization. Older mimalloc versions without the thread-heap statistics API leave these fields unavailable. Do not equate mimalloc committed with jemalloc active or mapped.

For jemalloc, refresh `epoch` and independently read the documented `stats.allocated`, `stats.active`, `stats.resident`, `stats.mapped`, and `stats.retained` controls. Keep `size_t` ABI types for mallctl values and check each returned size. Missing controls or stats-disabled builds make only the affected fields unavailable. Do not equate jemalloc resident/active/mapped with mimalloc committed/reserved.

System malloc, Scudo, and hardened_malloc remain unavailable unless a stable, verified query is added later. These values are allocator-native counters, never relabeled as a shared fragmentation score. API references: [mimalloc statistics API](https://microsoft.github.io/mimalloc/mimalloc-doc_8h_source.html) and [jemalloc mallctl statistics](https://jemalloc.net/jemalloc.3.html).

The worker samples the adapter snapshot while the staged alternating live set exists and emits backend-tagged metrics in raw results. Existing process RSS and Memguard span free-range counters stay in their current fields. Summary output adds per-backend, per-field medians and repeat counts only when present; it never aggregates across allocator types.

## Constraints and risks

- Stats support can be compile-time or runtime disabled. Allocation support and initialization remain successful when optional counters are missing.
- Jemalloc statistics require an epoch refresh and can add synchronization overhead; sample once outside the timed probe loop.
- Mimalloc v3's thread-heap getter is used on the single worker thread so outstanding staged allocations are included without depending on process-wide aggregation. Older versions or missing runtime symbols leave the snapshot unavailable.
- Different allocator metrics have different semantics and must not be compared as if numerically equivalent.
- macOS remains deferred.

## Acceptance

- Tests prove backend tags and per-field metrics are optional, correctly serialized, validated, summarized, and null when unavailable.
- Native optional-adapter runs record staged stats where supported, with workload checksums and 256 live allocations unchanged.
- Linux and Windows CI pass; no new dependencies are fetched or made mandatory.
- Design and release-gate docs state exactly which backends expose allocator-native staged metrics and retain open status where coverage is incomplete.
