# Balanced Profile Sharding Design

**Status:** Owner approved; the maintenance and observer lock order below is the implementation contract.

## Intent

Remove the single runtime mutex from eligible Balanced allocation and release operations after repeated native Linux and Windows evidence showed severe four-worker throughput collapse and tail latency. Preserve the Balanced profile's existing protection behavior and public configuration/API contracts.

## Goals

- Route eligible Balanced small slab and medium span allocations/releases through bounded shard-owned pools and slots.
- Preserve redzones, the existing sampled guard-page cadence, bounded FIFO quarantine, metadata lifecycle/generation/owner checks, live-byte limits, secure clearing behavior, event semantics, and out-of-memory behavior.
- Preserve fault-region classification for dedicated guarded mappings and quarantined dedicated mappings.
- Avoid lock-order cycles between shard locks, quarantine coordination, metadata shards, and the fault-region registry.
- Keep slow/unsupported/oversized/realloc/statistics/validation paths correct, using the general runtime lock when required.
- Validate native Linux and Windows x64/ARM64 CI, concurrency/regression tests, and paired application plus allocator benchmarks.
- Leave macOS deferred.

## Non-goals

- Do not disable, reduce, or re-label Balanced protections to improve benchmark numbers.
- Do not claim equivalent security with the Performance profile or claim DESIGN.md performance targets are met absent evidence.
- Do not change public C ABI, profile defaults, quarantine bounds/FIFO policy, or configuration schema.
- Do not redesign hardened/diagnostic profile internals unless shared code requires it to preserve behavior.

## Approaches considered

1. **Use the Performance fast path for Balanced.** Rejected: its eligibility requires no redzones, guard pages, or quarantine, so doing this would silently weaken protections.
2. **Shard all allocator work and replace every global operation.** Rejected as the first implementation: statistics, validation, realloc, shutdown, and cross-shard quarantine eviction require global consistency and make an unnecessarily broad synchronization rewrite.
3. **Extend fixed shard ownership to all Balanced requests while retaining global coordination only for unsupported allocations and whole-runtime views.** Selected: reuse eight fixed shards and shard the entire Balanced slot domain; allocate ordinary slab/span requests from shard-owned pools, while sampled guarded requests still receive dedicated mappings owned by the same shard. Preserve redzones on pooled allocations, atomic sampling across every allocation attempt, and bounded FIFO quarantine with separate maintenance coordination. Performance retains its current ownership partition.

## Required invariants

- Every Balanced live slot and reusable slot belongs to exactly one shard free-list domain, including slots for dedicated guarded mappings; only backing-pool choice differs. Performance keeps its existing half-sharded/half-general partition. No slot migrates between domains while runtime calls are active.
- A shard mutex protects its slot records and slab/span pools. No code may acquire a shard lock while holding a different shard lock.
- Quarantine FIFO and byte/count bounds use a queue mutex; a maintenance mutex serializes admission and eviction. A free first changes allocation metadata from `allocated` to `released` and subtracts live bytes while holding only its owner shard, then drops that shard before acquiring maintenance. Under maintenance, admission evicts FIFO entries one at a time: copy the head under queue, release queue, acquire only the victim shard, verify the entry's owner generation and `quarantined` lifecycle, reclaim it, then briefly update FIFO accounting under queue. Enqueue and its `released -> quarantined` metadata transition commit under maintenance. No path holds queue while waiting on a shard, and no path requests runtime while holding a shard or maintenance. The general serialized path follows the same split around queue maintenance.
- Guard sampling preserves the existing sequence rule: one guarded allocation per 16 Balanced allocation attempts (including requests that need the serialized fallback). The sequence uses an atomic counter. Sampled guarded allocations continue to use dedicated mappings and are never placed in slab/span pools.
- Redzone bytes and placement match the existing general allocator for all Balanced allocations.
- Metadata insert/release/reusable transitions remain checked and preserve generation/owner identity. Failed metadata commits release the backing token and slot exactly once.
- Metadata capacity must not depend on a single pointer-hash shard's occupancy when total fixed capacity remains. The metadata index stays bounded at 16,384 records, performs no dynamic allocation, retains pointer lookup and generation history, and has an adversarial clustered-address regression plus concurrent insert/find/release/reuse coverage. Any overflow placement/index must define a single lock order with allocator owner shards, quarantine maintenance, and metadata record locks.
- The metadata capacity correction is not yet implemented. A deterministic unit regression confirms that 1,025 live addresses mapping to one pointer-hash shard cannot all be inserted, despite the 16,384-record global capacity. Hosted Linux four-worker Balanced churn also fails with `out_of_memory` (latest: [run 48681787261](https://github.com/k18labs/memguard/actions/runs/48681787261)); the benchmark does not yet identify which `MetadataStore::insert` guard caused that allocation failure. Fix the metadata capacity cliff and prove the hosted failure path before claiming the two failures have the same cause.
- Quarantine retains the existing maximum entry count and byte budget. Dedicated quarantined mappings remain inaccessible and fault-registered; slab/span quarantine remains logical and does not protect the entire pool page.
- Lifecycle shared lock excludes shutdown/reinitialization while allocation/free operations run. Shutdown's exclusive lifecycle lock drains active calls, then takes maintenance and flushes FIFO entries by releasing queue before locking one owner shard at a time; it does not enter ordinary eviction while holding all shards.
- `realloc` remains on the existing globally serialized path and must correctly handle allocations originating in either slot domain.
- Statistics, heap validation and test observers obtain a coherent view using lifecycle shared, maintenance, runtime mutex, all shards ascending, then metadata and queue snapshots. Sharded operations never acquire runtime while holding a shard or maintenance; queue is never held while waiting on a shard. `realloc` remains on runtime-serialized handling, but must acquire maintenance only after releasing runtime for Balanced frees and then revalidate the pointer generation when it reacquires the runtime lock.

## Files and boundaries

- `src/alloc/allocator.cpp`: shard eligibility, Balanced fast allocate/free, fixed free-slot ownership, sampling counter, quarantine coordination and deterministic lock order.
- `tests/correctness/allocator_test.cpp`: tests for every new behavior, failure rollback, cross-shard frees, guard sampling, redzones, quarantine eviction/FIFO, shutdown, and mixed fast/general operations.
- `tests/benchmark/` and existing CI workflows: performance evidence and protocol correctness; no timing threshold in CI.
- `docs/design-coverage.md`, benchmark report, and `DESIGN.md`: update only from measured results and retain explicit limitations.

## Validation and acceptance

- Add tests first and demonstrate they fail before production implementation.
- The existing allocator correctness target passes, including full lifecycle/property/concurrency/fault tests.
- Native Linux and Windows x64/ARM64 CI and CodeQL pass.
- Sanitizer-compatible Linux tests pass; concurrency stress finds no data races/deadlocks.
- Repeat seven-run allocator studies and five-pair vNET daemon workloads on Windows and Linux from the exact source commit. Confirm checksums and operation counts match. Report latency, memory, dispersion, and raw data. Timing is evidence only; no benchmark pass threshold is added.
- Review lock ordering and failure rollback against each invariant above.
- Run lock-order/concurrency stress with sharded allocation/free racing guarded fallback, realloc, quarantine eviction, statistics, validation, and shutdown; run TSAN or equivalent where supported by the native environment.
- No macOS build or support claim is introduced.
