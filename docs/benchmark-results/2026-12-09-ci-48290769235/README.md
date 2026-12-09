# Native fragmentation study

The [hosted CI run](https://github.com/k18labs/memguard/actions/runs/48290769235) completed the fragmentation workload on Linux x86-64 and Windows x64 using PR merge revision `771958b7b25d4c87784397cfbd0721547bb8122b`, which includes PR head `2824acfcb41133b3cab7eb4413d3037571ce3179`. Raw workload JSON, generated summaries, and host/toolchain metadata are committed by platform.

Each run allocates 512 varied 4–16 KiB blocks, frees every other block, and keeps the remaining 256 live while making 20,000 deterministic allocate/free probes. Each platform ran seven repeats. Linux compared system malloc, memguard, mimalloc, jemalloc, and Scudo; Windows compared system malloc and memguard.

| Platform | Allocator | Probe throughput | vs system malloc | p99 probe latency | Process peak RSS |
|---|---|---:|---:|---:|---:|
| Linux x86-64 | system malloc | 8.790M/s | 1.00x | 120 ns | 5.91 MiB |
| Linux x86-64 | memguard | 3.400M/s | 0.39x | 291 ns | 13.53 MiB |
| Windows x64 | system malloc | 8.021M/s | 1.00x | 100 ns | 6.88 MiB |
| Windows x64 | memguard | 4.048M/s | 0.50x | 300 ns | 12.95 MiB |

At the staged point, memguard reported 2.52 MiB of span free space, a 31.1 KiB largest free range, and 2.49 MiB of fragmented free space, with 256 live allocations. The same staged counters appear on both platforms because they use the same workload and memguard implementation. System malloc, mimalloc, jemalloc, and Scudo do not expose comparable allocator-internal counters through this harness; their internal counter fields are `null`. Process peak RSS is shown separately and is not a fragmentation measure. After the probes, the harness releases the population and checks that memguard has no live allocations.

These results characterize this synthetic fragmentation pattern and its probe cost on the recorded runners. They do not provide a universal fragmentation ranking, measure incremental initial RSS, compare equivalent protection coverage, or establish the provisional performance targets. Full allocator fragmentation comparison remains open because equivalent internal free-space measures are unavailable for the other allocators.
