# Bounded thread cache design

## Intent

Implement the existing `allocator.thread_cache` option as a real, bounded optimization for eligible small allocations in the performance profile. This removes the current strict-mode startup failure and non-strict degradation for a feature already named in `DESIGN.md`.

## Goals

- Cache released small slab blocks per thread and reuse them before scanning the owning shard's slab pool.
- Keep all cache storage fixed-capacity and allocator-internal; do not allocate while registering, using, draining, or unregistering a cache.
- Preserve ownership metadata, generation checks, cross-thread frees, realloc behavior, live-byte budgets, and the existing fallback path.
- Keep cached blocks reachable and reusable after thread exit; drain all lanes on runtime shutdown and allow safe reinitialization.
- Make the supported scope and cache bounds visible in API and coverage documentation.

## Non-goals

- Caching medium spans, dedicated mappings, guarded or quarantined allocations, or allocations handled by the serialized protection path.
- Changing allocator shard selection when the option is disabled.
- Claiming that the cache meets the provisional throughput or RSS targets.

## Approaches

1. A per-shard shared cache is simple to drain, but it is not thread-local and keeps one shared lock on all cache operations.
2. Unregistered C++ thread-local arrays are private and fast, but cannot be safely drained by runtime shutdown or after a thread exits.
3. Fixed cache lanes embedded in the existing fast shards are selected by a trivial per-thread lane index. Threads that map to the same lane share it under the shard's existing mutex. The bounded lanes stay reachable after thread exit and are drained at runtime shutdown. This is the selected approach because it avoids TLS destructor registration, loader-lock work, and thread-exit callbacks.

## Design

- Support 8 lanes per shard across 8 fast shards, each holding at most 8 slab tokens. Each token retains its backing block and `AllocationToken`; the owner slot is returned to its existing shard free list as usual. Strict initialization rejects the option if the selected profile is not `performance` or secure clearing is enabled; non-strict initialization records `PROTECTION_DEGRADED` and continues without caching.
- Cache only slab blocks with capacities up to 2 KiB, so retained requested capacity is bounded at 1 MiB across all 64 lanes. The trivial thread-local lane index is assigned by a fixed atomic counter modulo 64; lane collisions are safe because the associated shard mutex protects lane contents. Requests that cannot use the performance fast path continue through the existing sharded or serialized allocator paths.
- A thread's preferred lane belongs to one stable fast shard. A freed token is cached only when that preferred lane belongs to the token's owner shard. Otherwise it is released to that shard's pool. Allocation checks its preferred lane, then the other lanes in its shard for a token whose capacity satisfies the request, then the shard pool. This lets a later thread reuse tokens left by an exited thread and prevents cached blocks from causing false pool exhaustion.
- Preserve the existing shard lock while changing allocation-slot and pool ownership. Cache counts and tokens are mutated under the associated shard lock. Lane contents remain globally reachable after a thread exits, so no thread-exit callback or C++ TLS destructor is needed.
- Shutdown first obtains the lifecycle write lock, refuses to proceed with live allocations as today, then drains all cache lanes before clearing shard pools. A successful shutdown leaves every lane empty, so runtime reinitialization starts cleanly while trivial per-thread lane indices remain valid.
- Cache exhaustion returns the token immediately to the shard pool. Lane collisions do not fail allocation; they only serialize through the existing shard mutex. Cache contents do not count as live requested bytes, but remain active slab tokens until reused or drained.
- Strict initialization succeeds when `thread_cache` is requested in a compatible configuration. No degradation event is emitted for the cache. Other optional-feature rules remain unchanged.

## Verification

Tests will cover strict and non-strict initialization, cache hit/reuse, the eight-token lane bound, cache-disabled behavior, cross-thread frees, reuse after the caching thread exits, shutdown draining and reinitialization, live-byte accounting, zeroed allocations, realloc grow/zero, and heap validation while tokens are cached. Existing native Linux and Windows x86-64 and ARM64 CI remains authoritative; macOS is out of scope.

## Risks

- A token must never be lost or present in both a thread cache and a pool free list. All transitions remain serialized by the token's shard mutex.
- Lane collisions and cross-lane reuse must never duplicate or lose a pool token; every lane mutation stays under its owning shard mutex.
- A cache retains slab capacity until reuse or shutdown. The fixed 1 MiB payload-capacity bound and shutdown drain limit that retention.
