# Balanced allocator sharding implementation plan

**Goal:** Remove Balanced small/medium allocation and release operations from the global runtime mutex without changing protection coverage or public behavior.

**Design:** `2026-12-10-balanced-profile-sharding-design.md`. Balanced owns the complete slot domain across eight shards. Guard sampling is atomic across every allocation attempt; sampled guarded requests use dedicated mappings under the selected shard. Quarantine remains a bounded FIFO coordinated separately from shard pool work.

## Checkpoints

1. **RED — Transaction regression tests.** Add tests for guard cadence, redzone damage, quarantine bounds/FIFO eviction, failed backing and metadata rollback, and stale owner generations. Establish expected failure for at least one test before production changes.
2. **GREEN — Balanced slot ownership.** Extend shard fixed free-slot ownership to the complete Balanced record range. Select the guard sample atomically before fast/fallback selection; retain dedicated guarded mappings; route ordinary redzone allocations through shard-owned slab/span pools. Keep Performance ownership and thread-cache behavior unchanged; keep Hardened/Diagnostic serialized.
3. **GREEN — Queue transaction.** Add generation-tagged quarantine entries plus the maintenance/queue mutexes. Centralize reserve/evict/enqueue/reclaim/accounting. Ensure frees enter maintenance without holding owner shard or runtime mutex; ensure eviction drops queue lock before locking owner shard. Preserve FIFO bounds and fault registry transitions. Route free, fallback free, realloc-to-zero and shutdown through this transaction.
4. **GREEN — Global observers and realloc.** Make realloc safely locate either slot domain and preserve the old allocation on failure. Stats, validation, capacity queries and test hooks take a stable snapshot in the specified order. Shutdown takes lifecycle exclusive and maintenance, then drains one entry at a time before clearing all pools.
5. **VERIFY — Local and hosted correctness.** Run full Debug/Release on Windows x64; run CI on Linux/Windows x64/ARM64, CodeQL, Linux ASan/UBSan and available race detection. Stress allocation/free/realloc/stats/validation/queue pressure and shutdown. Do not add macOS to any matrix.
6. **MEASURE — Performance and documentation.** Run seven-repeat allocator studies and five-pair stateful vNET daemon API workloads on Linux and Windows from the exact commit, confirm checksums/counts, retain raw results and document latency/memory/dispersion. Update DESIGN.md and coverage docs without treating relative speedup as proof the targets are met.
7. **OPEN — Metadata capacity and Balanced repeated studies.** The metadata insert path recycles the oldest reusable node only when the fixed global pool is full, under the pool mutex and canonical shard-lock order; active records remain indexed and retained same-address history increments generation. Deterministic tests pass for more than 1,024 live records in one pointer shard and over 32,000 distinct-address allocation/release cycles; local Windows Debug and Release CTest pass 65/65. Hosted Linux/Windows x64/ARM64 tests, Ubuntu 22.04 compatibility, Linux sanitizer/fuzz smoke, CodeQL and allocator-counter comparisons pass on PR head `16703ec`. The seven-repeat Linux and Windows allocator studies nevertheless fail during multiworker Balanced pair workloads. A local four-worker reproduction failed specifically in metadata insertion at worker iteration 178,910; slot exhaustion and OS mapping failure were ruled out for that reproduction. The precise bounded-table accounting/concurrency cause is not yet established, so the earlier per-shard capacity hypothesis is withdrawn. Experimental dynamic shard assignment and borrowing were reverted. The pre-fix hosted run [48703054259](https://github.com/k18labs/memguard/actions/runs/48703054259) documents the original failures. This checkpoint remains open until the metadata failure is diagnosed, a safe fix passes concurrent lifecycle/quarantine/ownership tests and repeated native Linux/Windows studies succeed.

## External release gates (not code checkpoints)

Worldwide legal clearance, an independent qualified security review, first stable ABI approval and baseline publication, allocator-wide comparable fragmentation evidence, representative application performance meeting the provisional targets, and exact tagged release verification require external or release-specific evidence. Keep each open until its exit evidence is attached. macOS is deferred by user direction.
## Review checklist

- Redzone layout, sampled guard cadence, quarantine maximum bytes and FIFO order unchanged.
- No shard-to-runtime-mutex acquisition; no simultaneous distinct shard locks; global snapshots lock shards in increasing order.
- Queue eviction uses generation-checked owner slots and cannot race a re-enqueue/reuse of the same index.
- Failed metadata insert, failed backing allocation, failed guard mapping, failed protection, and limit failures release live-byte reservations and owner slots exactly once.
- Concurrent realloc/free/validate/stats and shutdown cannot observe partially initialized or reclaimed slots.
- Timing evidence informs whether the redesign helps but does not become a CI threshold or unsupported performance claim.
