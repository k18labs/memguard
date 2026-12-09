# Hosted thread cache comparison

The [hosted CI run](https://github.com/k18labs/memguard/actions/runs/48307909169) compared memguard's performance profile with `allocator.thread_cache` disabled and enabled. Both adapters used the same settings except for that option. Each scenario ran seven repeats on native Ubuntu 24.04 x86-64 and Windows Server 2022 x64 runners. The recorded merge revision was `0cee1c029f6e1687fbea85df1fdf79bec49d86df`, including PR head `aaf364c7ede79ae98413c69bafb77b0be34db956`.

The table shows median throughput with the cache enabled relative to uncached memguard. Each value compares the two medians from the same host and workload. Values above 1.00x were faster in this run; values below 1.00x were slower.

| Workload | Linux x64, 1 worker | Linux x64, 4 workers | Windows x64, 1 worker | Windows x64, 4 workers |
|---|---:|---:|---:|---:|
| Pair | 1.013x | 0.908x | 1.008x | 1.011x |
| Churn | 1.013x | 0.978x | 1.047x | 0.894x |
| Request cache | 0.992x | 0.971x | 1.024x | 1.025x |
| Route index | 0.993x | 0.964x | 1.019x | 0.986x |
| Fragmentation | 1.043x | — | 0.995x | — |
| SQLite | 0.971x | — | — | — |

The cache did not produce a consistent throughput gain. Ratios ranged from 0.894x to 1.047x; the larger four-worker changes were slower in Linux pair and Windows churn. The study has no timing thresholds, and these medians from one run do not establish a general performance effect or meet the provisional DESIGN.md targets. Keep the cache opt-in until broader application results show a repeatable benefit.

Detailed summaries, raw results, and host metadata are in [`linux-x64/`](linux-x64/) and [`windows-x64/`](windows-x64/). The Linux study also includes mimalloc, jemalloc, Scudo, system malloc, and SQLite; Windows includes system malloc. Those cross-allocator measurements are informational and do not compare equivalent protection coverage.
