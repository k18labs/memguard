# SDD ledger — plan: docs/superpowers/plans/2026-12-10-balanced-profile-sharding.md

Base: 73100411f4a55d982f7d1cc8c22a7a47e104ff7d
Workspace: C:\Users\imattas\.codex\worktrees\memguard-balanced-sharding\memguard
Status: Active; allocator implementation and local Windows x64 Debug/Release validation are in progress. No patch commit or hosted patch validation yet.

Ruling: Replace the plan's initial free-before-maintenance lock claim with per-slot transaction ownership, then make queue admission/reclaim atomic under maintenance without holding queue while taking a shard. Reason: freeing must validate and transition its owner slot, while observers and shutdown require stable queue/accounting snapshots; the prior order permits an inversion. Cost if wrong: reduced concurrency or deadlock; validate with concurrent queue-pressure plus stats/validation stress before enabling the fast path.

Pre-flight interface map:
- Task 2 ownership consumes Task 1's transaction regression contracts: not yet implemented; test contract must cover guard cadence, redzones, quarantine transitions and rollback.
- Task 3 quarantine consumes Task 2's slot owner/generation identities; current Performance fast path uses owner_index+metadata_generation but queue entries lack generation.
- Task 4 snapshots consume Task 3's maintenance protocol; current observers lock runtime then all allocator shards and then metadata shards internally.

Task 1: complete — added mixed concurrent Balanced allocation/free and quarantine-bound regression; allocator and metadata targets pass baseline.
Task 1: complete — mixed concurrent Balanced allocation/free, guard cadence, quarantine-bound, and observer stress regressions pass.
Task 2: complete locally — Balanced fixed slots and slab/span backing use eight shard domains; allocation bypasses runtime mutex; guard cadence is atomic. Performance partition remains unchanged.
Task 3: complete locally — quarantine entries carry owner generation; Balanced free claims `allocated -> released` under its owner shard, drops that shard before maintenance admission, then revalidates generation before enqueue. Eviction releases the queue lock before taking one owner shard. Shutdown takes lifecycle exclusive, maintenance, runtime, drains the queue, then locks pools. Concurrent free race and FIFO pressure regressions pass.
Task 4: complete locally — positive-size realloc remains runtime-serialized while copying the old payload and then frees through the Balanced transaction; realloc-to-zero is sharded. Statistics, validation, and benchmark capacity snapshots take lifecycle, maintenance, runtime, then all shards ascending.
Local validation: Windows x64 Debug CTest 65/65 and Release CTest 65/65 pass. The allocator correctness executable passed five consecutive runs after the competing-free regression. `git diff --check` passes.
Outstanding: Linux and Windows x64/ARM64 hosted CI, CodeQL, sanitizer/race validation, and allocator/vNET benchmark runs must run on the patch commit. External release gates remain tracked separately.
