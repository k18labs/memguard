# Metadata accounting paired performance pilot — 2026-12-09

This seven-repeat same-host comparison isolates the metadata requested-byte accounting change. The baseline source is commit `516b380`; the candidate is the source change documented in the current work. Both were built with GCC 15.2.0 and CMake `RelWithDebInfo` under WSL2 on an AMD Ryzen 7 7800X3D (8 logical processors). Each fresh CLI process ran a 200,000 allocate/write/free pair workload with either one or four workers, for Memguard Performance and `system_malloc`. Revisions alternated by repeat to reduce order bias. The raw JSON files preserve each individual run and host metadata.

| Workers | Revision | Memguard median pairs/s (range) | System median pairs/s (range) | Median paired Memguard/system ratio (range) |
|---:|---|---:|---:|---:|
| 1 | baseline `516b380` | 9,560,605 (9,170,585–9,684,444) | 87,996,061 (80,548,146–91,880,603) | 0.110x (0.101–0.120x) |
| 1 | candidate | 9,105,322 (6,411,199–9,640,164) | 87,988,899 (74,574,358–91,872,542) | 0.108x (0.075–0.122x) |
| 4 | baseline `516b380` | 10,537,680 (9,053,065–11,044,703) | 297,191,614 (153,049,707–339,788,898) | 0.037x (0.029–0.069x) |
| 4 | candidate | 13,955,081 (13,469,944–15,623,201) | 228,379,850 (161,049,722–307,157,145) | 0.059x (0.044–0.090x) |

The single-worker median is effectively unchanged within run variation. Four-worker Memguard median throughput and its paired ratio to the system allocator are higher in this sample, but the ratio ranges overlap and system allocator throughput is highly variable under four workers. Treat the result as a local diagnostic signal, not proof that the change caused a portable gain. It is not a native Linux CI run, representative application workload, allocator-wide fragmentation result, or evidence that the provisional performance/RSS targets are met. The optimization removes a global active-byte atomic from metadata insertion and release; aggregate statistics now sum shard-local byte totals with overflow checking.

## Reproduction

The baseline was built from `516b380`; the candidate was built from the local source change before its commit. Both builds used the same GCC, CMake build type, workload, and benchmark CLI. Each of the 56 raw runs is in `raw/`, named `{before|after}-{workers}-{memguard|system_malloc}-{repeat}.json`. Each process executed:

```text
memguard benchmark --workload pair --allocator <memguard|system_malloc> --iterations 200000 --threads <1|4> --repeats 1
```
