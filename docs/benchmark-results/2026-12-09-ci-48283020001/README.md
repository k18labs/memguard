# Native allocator study after compact shard metadata

The labeled hosted study in [GitHub Actions run 48283020001](https://github.com/k18labs/memguard/actions/runs/48283020001) ran on the PR head `28cc000`; runner metadata records the merge checkout as `d091c05eb36195b3c58ebfdfeef40a48b2cc42a7`. Raw JSON, generated summaries, and runner metadata are retained in `linux-x64/` and `windows-x64/`.

## Memory result

The previous run, [48281815814](../2026-12-09-ci-48281815814/README.md), used a 16,384-lease `SpanPool` in every fast shard. The current version uses 1,024 leases per fast shard, matching its 1,024 owner slots, while the shared general-purpose pool retains 16,384 leases. A compile-time test bounds each fast pool below 128 KiB, so all eight pools use less than 1 MiB of fixed metadata.

| Host | Previous peak RSS | Current peak RSS | Change |
|---|---:|---:|---:|
| Ubuntu 24.04 x64 | 20.9–21.8 MiB | 11.1–11.9 MiB | about −10 MiB |
| Windows Server 2022 x64 | 21.1–21.2 MiB | 11.3–11.4 MiB | about −10 MiB |

Peak RSS is back near the earlier small-shard study, while four-worker pair/churn throughput remains close to the medium-sharded results. For example, four-worker memguard pair throughput was 3.38M ops/s on Linux and 5.44M ops/s on Windows in run 48281815814; the current run measured 3.33M and 5.34M ops/s. The pool-size reduction therefore recovered most of the added RSS without a visible throughput change in these runs.

## Current four-worker comparison

| Host | Workload | System malloc ops/s | Memguard ops/s | Memguard / system | Memguard p99 |
|---|---|---:|---:|---:|---:|
| Ubuntu 24.04 x64 | Pair | 86,225,089 | 3,334,590 | 0.04x | 6.0 µs |
| Ubuntu 24.04 x64 | Churn | 84,662,508 | 3,480,931 | 0.04x | 3.5 µs |
| Windows Server 2022 x64 | Pair | 7,024,439 | 5,340,568 | 0.76x | 3.5 µs |
| Windows Server 2022 x64 | Churn | 14,278,932 | 5,096,441 | 0.36x | 2.7 µs |

Request-cache workloads still favor system malloc, especially on Linux: memguard reached 0.53x and 0.18x of system throughput at one and four workers. This workload mostly measures small allocations, which the medium-span change does not affect. Memguard also remains slower than system malloc on all measured four-worker workloads. Timing is informational, runner load varies between runs, and these microbenchmarks do not establish `DESIGN.md` targets or representative application performance.

## Runner details

- Linux: Ubuntu 24.04.5, Intel Xeon Platinum 8573C, 4 logical processors, GCC 13.3.0, glibc 2.39. Scudo, mimalloc, and jemalloc were measured.
- Windows: Windows Server 2022, AMD64 Family 25 Model 1, 4 logical processors, MSVC 19.44.35230.0.
- Pair and churn: 200,000 iterations, 7 repeats, 1 and 4 workers. Request cache: 50,000 iterations, 7 repeats.
