# Native allocator comparison — 2026-12-09

This report records the labeled PR study from [GitHub Actions run 48264272752](https://github.com/k18labs/memguard/actions/runs/48264272752). The PR head was `4e1559e`; the benchmark jobs ran merge ref `8218b041735762477cbd59971a880e7d52f0cf4c`, recorded in each `metadata.json`. Both study jobs passed. The full raw JSON, per-allocator summaries, and host metadata are retained beside this report.

## Method

The Linux x64 runner used Ubuntu 24.04, glibc 2.39, GCC 13.3, and an Intel Xeon Platinum 8573C. It compared `system_malloc`, memguard, mimalloc, jemalloc, and Scudo. The Windows x64 runner used Windows Server 2022, MSVC 19.44.35230.0, and an AMD64 Family 25 Model 17 CPU. It compared the Windows system allocator and memguard. These are separate host studies; do not rank the Linux and Windows rows against each other.

Both studies used Release builds and memguard's `performance` profile, with optional diagnostics, guards, redzones, quarantine, and stack traces disabled. Each workload used seven repeats at one and four workers. Pair and churn used 200,000 iterations per worker; request-cache used 50,000. Ratios compare each allocator's median throughput with `system_malloc` from the same scenario. Latency percentiles are sampled operation latency. Peak RSS is the median of the per-run process peak RSS values.

## Median throughput and variability

| Platform | Workload | Workers | Memguard / system | Memguard CV | System CV |
|---|---|---:|---:|---:|---:|
| Linux x64 | pair | 1 | 3.12% | 0.041 | 0.077 |
| Linux x64 | pair | 4 | 0.82% | 0.013 | 0.228 |
| Linux x64 | churn | 1 | 4.23% | 0.033 | 0.214 |
| Linux x64 | churn | 4 | 1.10% | 0.030 | 0.300 |
| Linux x64 | request-cache | 1 | 56.65% | 0.013 | 0.014 |
| Linux x64 | request-cache | 4 | 6.02% | 0.026 | 0.083 |
| Windows x64 | pair | 1 | 9.59% | 0.043 | 0.278 |
| Windows x64 | pair | 4 | 5.17% | 0.044 | 0.252 |
| Windows x64 | churn | 1 | 13.29% | 0.037 | 0.508 |
| Windows x64 | churn | 4 | 1.97% | 0.028 | 0.263 |
| Windows x64 | request-cache | 1 | 36.08% | 0.013 | 0.035 |
| Windows x64 | request-cache | 4 | 10.23% | 0.011 | 0.018 |

## Memguard latency and memory observations

| Platform | Workload | Workers | p50 / p95 / p99 latency (ns) | Peak RSS (MiB) | Reserved virtual memory (MiB) |
|---|---|---:|---:|---:|---:|
| Linux x64 | pair | 1 | 229 / 352 / 399 | 8.64 | 1.38 |
| Linux x64 | pair | 4 | 455 / 80,831 / 184,716 | 9.21 | 1.38 |
| Linux x64 | churn | 1 | 224 / 350 / 412 | 8.74 | 1.38 |
| Linux x64 | churn | 4 | 591 / 59,328 / 129,057 | 9.58 | 1.38 |
| Linux x64 | request-cache | 1 | 508 / 1,209 / 1,300 | 9.06 | 1.25 |
| Linux x64 | request-cache | 4 | 5,879 / 32,961 / 49,050 | 9.48 | 1.25 |
| Windows x64 | pair | 1 | 500 / 600 / 700 | 8.93 | 1.38 |
| Windows x64 | pair | 4 | 700 / 49,200 / 268,700 | 8.99 | 1.38 |
| Windows x64 | churn | 1 | 500 / 900 / 1,000 | 8.93 | 1.38 |
| Windows x64 | churn | 4 | 700 / 47,600 / 246,300 | 9.07 | 1.38 |
| Windows x64 | request-cache | 1 | 1,000 / 1,900 / 2,000 | 8.91 | 1.19 |
| Windows x64 | request-cache | 4 | 1,900 / 18,000 / 177,900 | 8.97 | 1.19 |

## Interpretation and limits

This run shows a large throughput cost for memguard on pair and churn, especially at four workers. The allocator's global mutex serializes worker operations, so the weak multithreaded results are consistent with the current implementation. The recent hot-path counter change removes two metadata statistics lock acquisitions per allocation; this one run does not establish a before/after performance improvement because the earlier run used different host CPUs.

Several `system_malloc` rows have high repeat variation, and memguard's four-worker p95/p99 latencies show long tails. Treat these as a diagnostic comparison from one hosted run, not a general allocator ranking. The peak RSS figures are workload peaks, not incremental initial RSS, and the study does not measure long-lived fragmentation, an application workload, or equal protection coverage. No provisional `DESIGN.md` performance or memory target is claimed as met.

Request-cache counts and checksums matched across every allocator and repeat. The raw artifacts and complete comparison rows are in [`linux-x64`](linux-x64/) and [`windows-x64`](windows-x64/). Study setup and rerun instructions are documented in [native Linux study](../native-linux-study.md) and [native Windows study](../native-windows-study.md).
