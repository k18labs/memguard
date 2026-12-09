# Native allocator study after medium-span sharding

The labeled study in [GitHub Actions run 48281815814](https://github.com/k18labs/memguard/actions/runs/48281815814) ran on the PR head `b382431`; the runner metadata records the merge checkout as `53d24331e446389943a89ad0ee852b8a389990b6`. Raw JSON, generated summaries, and runner metadata are retained in `linux-x64/` and `windows-x64/`.

## Matched hosted snapshot

The following compares the earlier hosted study at `48277598062` (after small slab sharding) with this run (after medium-span sharding). Workloads, iteration counts, and runner types match, but these are separate hosted runs and timing remains informational.

| Host | Workload | Workers | Earlier memguard ops/s | Medium-sharded ops/s | Throughput change | p99 latency earlier → current |
|---|---|---:|---:|---:|---:|---:|
| Ubuntu 24.04 x64 | Pair | 1 | 1,049,820 | 4,122,656 | 3.9x | 360 ns → 356 ns |
| Ubuntu 24.04 x64 | Pair | 4 | 607,510 | 3,384,850 | 5.6x | 211.1 µs → 8.1 µs |
| Ubuntu 24.04 x64 | Churn | 1 | 919,530 | 4,104,844 | 4.5x | 381 ns → 370 ns |
| Ubuntu 24.04 x64 | Churn | 4 | 620,410 | 3,343,564 | 5.4x | 145.0 µs → 3.1 µs |
| Windows Server 2022 x64 | Pair | 1 | 1,424,107 | 5,826,521 | 4.1x | 700 ns → 300 ns |
| Windows Server 2022 x64 | Pair | 4 | 312,237 | 5,438,902 | 17.4x | 274.1 µs → 3.0 µs |
| Windows Server 2022 x64 | Churn | 1 | 760,505 | 4,832,727 | 6.4x | 1,100 ns → 400 ns |
| Windows Server 2022 x64 | Churn | 4 | 304,853 | 5,193,487 | 17.0x | 275.9 µs → 2.4 µs |

The four-worker pair/churn improvement is consistent with those medium allocation sizes now reusing shard-owned spans instead of serializing on the global allocator lock. Request-cache traffic mostly uses small allocations and did not improve: memguard/system throughput was 0.50x and 0.21x on Linux (previously 0.61x and 0.31x), and 0.69x and 0.40x on Windows (previously 0.70x and 0.42x). Small-allocation bookkeeping remains a separate bottleneck.

## Memory and limits

Memguard peak RSS increased from about 10.4–11.5 MiB to 20.9–21.8 MiB across the measured workers and hosts. The approximately 10 MiB increase matches the roughly 11.2 MiB of fixed metadata for eight `SpanPool` instances. At four workers, reported reserved allocator memory increased from 2.5 MiB to 5.5 MiB, with 3.0 MiB fragmented free space. Shard arenas are bounded to 64 MiB total. This memory cost is material and needs evaluation against the initial-RSS and overhead targets in `DESIGN.md`.

## Runner details and limits

- Linux: Ubuntu 24.04.5, Intel Xeon Platinum 8573C, 4 logical processors, GCC 13.3.0, glibc 2.39. Scudo, mimalloc, and jemalloc were also measured.
- Windows: Windows Server 2022, AMD64 Family 25 Model 1, 4 logical processors, MSVC 19.44.35230.0.
- Pair and churn: 200,000 iterations, 7 repeats, 1 and 4 workers. Request cache: 50,000 iterations, 7 repeats.
- The medium-sharded allocator remains slower than system malloc on every workload shown. These microbenchmarks do not establish `DESIGN.md` targets, equivalent protection coverage, or representative application performance.
