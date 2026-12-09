# Bounded thread cache implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement a bounded cache for released small slab blocks when `allocator.thread_cache = true`.

**Architecture:** Add eight fixed cache lanes to each of the eight existing fast shards. A trivial thread-local lane index selects a preferred lane; under the existing shard mutex, allocation checks that lane and then other lanes in the shard before the pool. Cross-shard frees return directly to their owning pool. Shutdown drains all lanes before clearing pools.

**Tech Stack:** C++20, fixed `std::array` storage, existing shard mutexes, CMake/CTest.

**Spec:** [2026-12-09-memguard-thread-cache-design.md](../specs/2026-12-09-memguard-thread-cache-design.md)

## Global Constraints

- Do not work on macOS; retain Linux and Windows x86-64/ARM64 support.
- Do not add dynamic allocation, TLS destructors, thread-exit callbacks, or new dependencies to allocator paths.
- Cache at most eight slab tokens per lane, with eight lanes per shard and eight shards; cache slab capacities only through 2 KiB.
- Cached capacity is not live requested memory; each token remains active in exactly one cache lane until reused or returned to its pool.
- Existing ownership validation, double-free behavior, realloc guarantees, pool generation checks, and `thread_cache = false` behavior remain intact.
- Cache operations use the existing owner-shard mutex and do not add a nested cache lock.

## Review Focus

- A token moves exactly once among a live slot, one cache lane, and the pool free list; tests assert bounded counts and valid reuse.
- Cached blocks cannot cause false slab exhaustion; tests exercise reuse across lanes before allocator fallback.
- A free from a thread assigned to a different shard remains routed to the allocation's owner shard; tests cover concurrent cross-thread free and validation.
- Cached blocks are not counted as live bytes and do not let the live-byte limit be bypassed; tests check stats and limit behavior after free/reuse.
- Shutdown drains every lane only after rejecting live allocations; tests cover busy shutdown, successful drain, and runtime reinitialization.

## File Structure

- `src/alloc/allocator.cpp`: fixed lane storage, lane selection, cache transfer/reclaim, shutdown draining, and test hook implementation.
- `src/alloc/allocator_test_hooks.hpp`: bounded cache-count and current-lane observations for correctness tests.
- `tests/correctness/allocator_test.cpp`: initialization, reuse, bounds, cross-thread, reinitialization, and accounting tests.
- `docs/api/c-abi.md`, `docs/design-coverage.md`, `README.md`: supported cache scope and remaining profile limitations.

---

### Task 1: Implement and verify slab cache reuse

**Files:**
- Modify: `src/alloc/allocator.cpp`
- Modify: `src/alloc/allocator_test_hooks.hpp`
- Modify: `tests/correctness/allocator_test.cpp`

**Interfaces:**
- `allocator.thread_cache` remains `RuntimeConfig::thread_cache`.
- Add `memguard::alloc::testing::cached_slab_token_count() noexcept`, returning the sum of tokens held by all fixed lanes.
- Add `memguard::alloc::testing::thread_cache_lane_index() noexcept` to let concurrency tests identify threads assigned to different lanes in the same shard.
- Lanes are addressed within a shard by the global trivial TLS lane index: `shard = lane % 8`, `lane_in_shard = lane / 8`.

- [x] **Step 1: Add test-only observers and write failing behavior tests**

- Add both test-only observers as scaffolding, then tests for compatible and incompatible strict initialization, bounded token reuse, exact reuse across lanes, token reachability after worker exit, cross-thread free, live-byte limit preservation, realloc grow/zero, busy shutdown, successful drain/reinitialization, and the cache-disabled path. Configure cache behavior tests with the performance profile, guards off, redzones off, quarantine off, and `thread_cache = true`. The bound test allocates nine small slab blocks, frees them all, asserts eight cached tokens, asserts zero live allocations/bytes and a valid heap, allocates one block and asserts the cache count drops to seven, frees it and asserts the count returns to eight, then shuts down and asserts zero cached tokens. The lane test records the main thread's lane, launches workers until one receives a different lane in the same shard, has that worker allocate/free a small slab block, then asserts the main thread reuses that exact cached address before consulting the pool.

- [x] **Step 2: Run the correctness target and verify the expected failure**

Run the configured allocator correctness test executable. Expected: strict initialization accepts a compatible cache request, and the cache-bound assertions fail because no tokens are cached.

- [x] **Step 3: Implement fixed cache lanes, slab-token transfer, and shutdown drain**

Embed eight lanes in each `FastShard`, each with eight fixed entries containing `void* block` and `AllocationToken`. Use a trivially destructible TLS lane index assigned from a static atomic counter modulo 64. On eligible small allocation, under the owner shard mutex, try a capacity-compatible token in the preferred lane, then any other lane in that shard, then `SlabPool::allocate`. On deallocation, cache a small slab token in the current thread's lane only if it belongs to the owner shard and the lane has capacity; otherwise release it to the pool. Return metadata owner slots as before. Compatible strict cache requests initialize normally; incompatible strict requests fail and non-strict requests emit degradation. Implement the count hook under shard locks and drain all cache tokens before shutdown clears the slab pools.

- [x] **Step 4: Re-run the targeted correctness tests**

Run the allocator correctness target. Expected: every new cache behavior test passes; existing allocator lifecycle and pool generation tests remain green.

---

### Task 2: Document and verify the bounded cache

**Files:**
- Modify: `docs/api/c-abi.md`
- Modify: `docs/design-coverage.md`
- Modify: `README.md`

**Interfaces:**
- Task 1's `RuntimeConfig::thread_cache` option and cache implementation.

- [x] **Step 1: Document supported cache behavior**

Document the fixed lane count, token limit, <=2-KiB scope, reuse after thread exit, shutdown drain, and uncached medium/protected paths in the C ABI docs, design coverage, and README.

- [x] **Step 2: Review documentation and whitespace**

Run `git diff --check` and review the docs against the spec. Expected: all three files describe the same bounds and do not claim larger allocation paths are cached.

- [x] **Step 3: Run allocator correctness and full local suites**

Run the configured full CTest suite on Windows x64 and Linux x86-64. Expected: all tests pass, including concurrency, realloc, configuration, C/C++/Rust integration, and cache lifecycle coverage.

- [ ] **Step 4: Review, commit, push, and check hosted CI**

Run `git diff --check`, review the complete diff, commit the cache implementation, push `feat/offline-symbolization`, and verify Linux/Windows x64 and ARM64 CI plus CodeQL and the labeled benchmark-study jobs.

---

## Execution rulings

- The user authorized autonomous implementation and specified subagent use. This feature has tightly coupled cache, slot, pool, and shutdown behavior, so it is implemented in this session with independent design and test reviews rather than split into concurrent code-writing tasks.
- Shared-library unloading while calls are active remains outside the existing allocator lifecycle contract; explicit shutdown continues to require zero live allocations and now drains cache lanes.
