# Current-main allocator benchmarks — 2026-12-09

These native studies were manually dispatched on current `main` at `64df1d5f22b387ee8fda3d0e95603e653e883595`. The commit contains the metadata accounting change; the later commits through `64df1d5` only update documentation. The [Linux run](https://github.com/k18labs/memguard/actions/runs/48382883533) and [Windows run](https://github.com/k18labs/memguard/actions/runs/48382887873) both passed. Repeated raw measurements, summaries, and host/compiler metadata are stored in `linux-x64/` and `windows-x64/`.

| Workload | Platform | Workers | Memguard Performance / system `malloc` median throughput |
|---|---|---:|---:|
| Pair | Linux x86-64 | 1 | 0.12x |
| Pair | Linux x86-64 | 4 | 0.05x |
| Pair | Windows x64 | 1 | 0.44x |
| Pair | Windows x64 | 4 | 0.60x |
| Route-index harness | Linux x86-64 | 1 | 0.64x |
| Route-index harness | Linux x86-64 | 4 | 0.35x |
| Route-index harness | Windows x64 | 1 | 0.66x |
| Route-index harness | Windows x64 | 4 | 0.47x |
| SQLite custom-allocator harness | Linux x86-64 | 1 | 0.71x |
| Fragmentation harness | Linux x86-64 | 1 | 0.31x |
| Fragmentation harness | Windows x64 | 1 | 0.46x |

The Linux run used Ubuntu 24.04, GCC 13.3.0, an Intel Xeon 6975P-C runner with four logical processors, mimalloc 2.1.2, jemalloc 5.3.0, Scudo and SQLite. The Windows run used Windows Server 2022, MSVC 19.44, and an AMD64 Family 26 Model 2 runner with four logical processors. Both used seven repeats and reported dispersion, latency samples, and per-process peak RSS. The Linux `pair` Memguard median was 6.43M pairs/s at one worker and 4.56M at four workers; the corresponding system allocator medians were 53.60M and 90.18M. The Windows medians were 6.67M and 8.23M versus 15.10M and 13.67M for system `malloc`.

These remain allocator and application-shaped harness workloads, not a representative end-to-end K18Labs application. Route-index uses a synthetic deterministic table. SQLite uses an in-memory custom allocator adapter. Process peak RSS is reported separately and does not measure incremental initial RSS. The fragmentation harness reports Memguard's internal span counters, which have no directly comparable counterpart for the other allocators. The results do not establish that the provisional application-overhead or RSS targets are met. Allocator threshold tuning, representative application performance, and comparable allocator-wide fragmentation remain open.

The optional thread cache produced little or inconsistent change across these workloads; see the raw summaries for each worker count. The Balanced profile was substantially slower than Performance on these workloads, as expected from its current protection settings, and does not represent the design's general application-overhead target.
