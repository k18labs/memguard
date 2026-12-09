# Native allocator study after performance sharding

The labeled study in [GitHub Actions run 48277598062](https://github.com/k18labs/memguard/actions/runs/48277598062) ran on the PR containing allocator sharding (`e8393ea`). The workflow's merge checkout was `a945e5808703e5dbcc3dc11d438cbb3038488edf`, recorded in both metadata files. Raw JSON, generated summaries, and runner metadata are retained in `linux-x64/` and `windows-x64/`.

## Throughput snapshot

| Host | Workload | Workers | System malloc (ops/s) | Memguard (ops/s) | Memguard / system |
|---|---|---:|---:|---:|---:|
| Ubuntu 24.04 x64 | Pair | 1 | 52,497,779 | 1,049,820 | 0.02x |
| Ubuntu 24.04 x64 | Pair | 4 | 92,149,390 | 607,510 | 0.01x |
| Ubuntu 24.04 x64 | Churn | 1 | 33,879,952 | 919,530 | 0.03x |
| Ubuntu 24.04 x64 | Churn | 4 | 54,604,754 | 620,410 | 0.01x |
| Ubuntu 24.04 x64 | Request cache | 1 | 2,856,487 | 1,746,118 | 0.61x |
| Ubuntu 24.04 x64 | Request cache | 4 | 8,654,751 | 2,693,909 | 0.31x |
| Windows Server 2022 x64 | Pair | 1 | 10,182,781 | 1,424,107 | 0.14x |
| Windows Server 2022 x64 | Pair | 4 | 7,820,336 | 312,237 | 0.04x |
| Windows Server 2022 x64 | Churn | 1 | 7,511,794 | 760,505 | 0.10x |
| Windows Server 2022 x64 | Churn | 4 | 14,066,602 | 304,853 | 0.02x |
| Windows Server 2022 x64 | Request cache | 1 | 2,039,692 | 1,435,750 | 0.70x |
| Windows Server 2022 x64 | Request cache | 4 | 5,603,889 | 2,359,169 | 0.42x |

This run measures the post-change allocator against the platform allocator. It is not a hosted before/after comparison. The locally matched before/after pilot is documented in [2026-12-09-local-fast-sharding](../2026-12-09-local-fast-sharding/README.md). The request-cache workload is closer to parity than pair and churn, while four-worker pair and churn runs show high p95/p99 latency for memguard. Peak RSS was about 10.4–11.5 MiB for memguard on Linux and 10.6–10.8 MiB on Windows; those totals include the benchmark process and workload. No result here establishes DESIGN.md targets or performance with equivalent protection settings.

## Runner details

- Linux: Ubuntu 24.04.5, AMD EPYC 9V74, 4 logical processors, GCC 13.3.0, glibc 2.39. Scudo, mimalloc, and jemalloc were also installed and measured; see the full summary and raw files.
- Windows: Windows Server 2022, AMD64 Family 25 Model 1, 4 logical processors, MSVC 19.44.35230.0.
- Pair and churn: 200,000 iterations, 7 repeats, 1 and 4 workers.
- Request cache: 50,000 iterations, 7 repeats, 1 and 4 workers.

These are bounded microbenchmarks from hosted runners. They do not replace representative application workloads, fragmentation studies, or an independent security review.
