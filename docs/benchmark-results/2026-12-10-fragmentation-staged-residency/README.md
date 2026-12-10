# Staged fragmentation workload: process residency evidence

## Scope

This adds a whole-process resident-set measurement at the staged-hole point in the existing fragmentation workload. Each isolated worker allocates 512 blocks sized from 4 KiB through 16 KiB, releases alternating blocks (256 remain live), records RSS immediately before staging and after releases, then runs 20,000 allocation/free probes. Seven repeats are run for each allocator. The staged RSS delta is measured before the timed probe loop; it includes resident allocator metadata, runtime/library state, and pages. It is not an allocator-internal fragmentation measure.

Native runs: [Linux workflow 48638280772](https://github.com/k18labs/memguard/actions/runs/48638280772) and [Windows workflow 48638254344](https://github.com/k18labs/memguard/actions/runs/48638254344). Both passed on Memguard commit `5c66d03526eccacbebec337353f09555324a6241`. The workflow and source support Linux and Windows only; macOS remains deferred.

## Results

Staged RSS values below are medians across seven isolated processes. Ranges show minimum to maximum repeat. Throughput ratios compare each allocator's median against the system allocator's median for the same host; they are informational.

### Linux x86-64

| Allocator | Median probes/s | Ratio to system | Staged process RSS delta, MiB (range) |
|---|---:|---:|---:|
| system_malloc | 9,395,922 | 1.000x | 2.086 (2.086–2.090) |
| memguard (Performance) | 3,419,272 | 0.364x | 2.988 (2.957–3.004) |
| memguard_thread_cache (Performance) | 3,498,079 | 0.372x | 2.977 (2.953–2.992) |
| memguard_balanced | 70,975 | 0.008x | 3.137 (3.129–3.164) |
| mimalloc | 5,965,414 | 0.635x | 3.844 (3.844–3.844) |
| jemalloc | 5,712,939 | 0.608x | 3.344 (3.344–3.344) |
| Scudo | 3,231,381 | 0.344x | 2.254 (2.094–2.273) |

### Windows x64

| Allocator | Median probes/s | Ratio to system | Staged process RSS delta, MiB (range) |
|---|---:|---:|---:|
| system_malloc | 6,281,210 | 1.000x | 3.242 (3.234–3.285) |
| memguard (Performance) | 3,574,173 | 0.569x | 2.902 (2.898–2.953) |
| memguard_thread_cache (Performance) | 3,619,975 | 0.576x | 2.926 (2.914–2.930) |
| memguard_balanced | 104,331 | 0.017x | 3.066 (3.051–3.074) |

All seven Linux backends and all four Windows backends returned identical logical checksums across their seven repeats. Every run performed 20,000 probes after staging the same 256 live allocations. Raw per-workload JSON, metadata, and summaries are preserved in [`linux/`](linux/) and [`windows/`](windows/).

## Limits and interpretation

The staged delta is a cross-backend observation of process resident memory, not allocator-reported free space, fragmentation, committed bytes, or retained heap capacity. OS page residency, runtime initialization, allocator implementation, and runner behavior affect it. It should be compared only within each host and this exact workload. Small or negative deltas are possible and must remain visible. It does not establish a general allocator ranking.

The existing allocator-specific span counters remain available only for Memguard. The payload-capacity sample is a separate fully-live request-size-class slack measure. Neither metric provides directly comparable allocator-wide fragmentation for system malloc, mimalloc, jemalloc, and Scudo. The allocator-wide fragmentation gate therefore remains open, as do the representative application and provisional performance-target gates.

## Reproduction

The manual Linux and Windows allocator-study workflows build Release CLIs and run the same deterministic suite. The Linux run uses system malloc, Memguard profiles, mimalloc, jemalloc, and Scudo; Windows uses system malloc and Memguard profiles. Raw JSON records each process’s staged baseline, staged-hole RSS, signed delta, throughput, counts, checksum, and process-memory metadata. The source change also increments the private worker protocol to version 4. The updated summary generator reports median staged-process RSS delta without relabeling it as allocator fragmentation.
