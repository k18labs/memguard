# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 15100607.80 | 1.00x | n/a | 100 / 100 / 200 | 3.86 | n/a | n/a | n/a | n/a | n/a | 1.87x | 0.259 |
| pair | 1 | memguard | performance | 6671625.91 | 0.44x | n/a | 200 / 200 / 200 | 11.43 | 1.38 | 0.00 | n/a | n/a | n/a | 1.25x | 0.065 |
| pair | 1 | memguard_thread_cache | performance | 6732216.01 | 0.45x | 1.01x | 200 / 200 / 200 | 11.43 | 1.38 | 0.00 | n/a | n/a | n/a | 1.23x | 0.063 |
| pair | 1 | memguard_balanced | balanced | 668067.16 | 0.04x | n/a | 800 / 5500 / 6900 | 16.20 | 29.44 | 0.04 | n/a | n/a | n/a | 1.18x | 0.050 |
| pair | 4 | system_malloc | n/a | 13666009.56 | 1.00x | n/a | 100 / 300 / 2200 | 4.40 | n/a | n/a | n/a | n/a | n/a | 1.88x | 0.208 |
| pair | 4 | memguard | performance | 8234764.91 | 0.60x | n/a | 400 / 1100 / 2400 | 11.56 | 5.50 | 3.00 | n/a | n/a | n/a | 1.07x | 0.021 |
| pair | 4 | memguard_thread_cache | performance | 7317825.03 | 0.54x | 0.89x | 300 / 1300 / 2700 | 11.55 | 5.44 | 3.00 | n/a | n/a | n/a | 1.24x | 0.080 |
| pair | 4 | memguard_balanced | balanced | 274410.31 | 0.02x | n/a | 1600 / 50600 / 501800 | 20.22 | 29.50 | 0.21 | n/a | n/a | n/a | 1.09x | 0.029 |
| churn | 1 | system_malloc | n/a | 19990604.42 | 1.00x | n/a | 100 / 100 / 100 | 3.89 | n/a | n/a | n/a | n/a | n/a | 3.98x | 0.341 |
| churn | 1 | memguard | performance | 6377083.31 | 0.32x | n/a | 200 / 200 / 200 | 11.43 | 1.38 | 0.00 | n/a | n/a | n/a | 1.10x | 0.029 |
| churn | 1 | memguard_thread_cache | performance | 6505651.78 | 0.33x | 1.02x | 200 / 200 / 200 | 11.43 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.008 |
| churn | 1 | memguard_balanced | balanced | 454060.02 | 0.02x | n/a | 900 / 10300 / 11200 | 16.20 | 29.44 | 0.04 | n/a | n/a | n/a | 1.13x | 0.044 |
| churn | 4 | system_malloc | n/a | 19207913.66 | 1.00x | n/a | 100 / 300 / 3600 | 4.40 | n/a | n/a | n/a | n/a | n/a | 2.76x | 0.297 |
| churn | 4 | memguard | performance | 8097739.72 | 0.42x | n/a | 400 / 1100 / 2300 | 11.57 | 5.50 | 3.00 | n/a | n/a | n/a | 1.11x | 0.038 |
| churn | 4 | memguard_thread_cache | performance | 6796877.85 | 0.35x | 0.84x | 400 / 1400 / 2700 | 11.57 | 5.50 | 3.00 | n/a | n/a | n/a | 1.17x | 0.059 |
| churn | 4 | memguard_balanced | balanced | 276626.68 | 0.01x | n/a | 1600 / 39000 / 412000 | 20.41 | 29.76 | 0.61 | n/a | n/a | n/a | 1.11x | 0.037 |
| request-cache | 1 | system_malloc | n/a | 3080657.78 | 1.00x | n/a | 300 / 600 / 700 | 3.64 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.012 |
| request-cache | 1 | memguard | performance | 1961507.38 | 0.64x | n/a | 400 / 900 / 1000 | 11.41 | 1.19 | 0.00 | n/a | n/a | n/a | 1.03x | 0.010 |
| request-cache | 1 | memguard_thread_cache | performance | 1956311.65 | 0.64x | 1.00x | 400 / 800 / 1000 | 11.42 | 1.19 | 0.00 | n/a | n/a | n/a | 1.05x | 0.014 |
| request-cache | 1 | memguard_balanced | balanced | 202584.90 | 0.07x | n/a | 4300 / 11200 / 14700 | 12.00 | 3.62 | 0.00 | n/a | n/a | n/a | 1.03x | 0.013 |
| request-cache | 4 | system_malloc | n/a | 8673892.02 | 1.00x | n/a | 600 / 900 / 1000 | 3.79 | n/a | n/a | n/a | n/a | n/a | 1.08x | 0.025 |
| request-cache | 4 | memguard | performance | 3742276.88 | 0.43x | n/a | 1100 / 1900 / 3100 | 11.49 | 4.75 | 3.00 | n/a | n/a | n/a | 1.11x | 0.038 |
| request-cache | 4 | memguard_thread_cache | performance | 3842333.68 | 0.44x | 1.03x | 1100 / 1900 / 2800 | 11.50 | 4.75 | 3.00 | n/a | n/a | n/a | 1.09x | 0.028 |
| request-cache | 4 | memguard_balanced | balanced | 87089.19 | 0.01x | n/a | 18800 / 221700 / 488400 | 12.16 | 4.62 | 0.00 | n/a | n/a | n/a | 1.05x | 0.020 |
| route-index | 1 | system_malloc | n/a | 2475063.73 | 1.00x | n/a | 800 / 1200 / 1400 | 3.97 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| route-index | 1 | memguard | performance | 1638028.47 | 0.66x | n/a | 1000 / 1800 / 2200 | 11.82 | 1.62 | 0.00 | n/a | n/a | n/a | 1.03x | 0.010 |
| route-index | 1 | memguard_thread_cache | performance | 1633679.95 | 0.66x | 1.00x | 1000 / 1800 / 2400 | 11.82 | 1.62 | 0.00 | n/a | n/a | n/a | 1.46x | 0.110 |
| route-index | 1 | memguard_balanced | balanced | 216815.56 | 0.09x | n/a | 6000 / 9800 / 12000 | 12.92 | 5.30 | 0.00 | n/a | n/a | n/a | 1.05x | 0.017 |
| route-index | 4 | system_malloc | n/a | 7718431.61 | 1.00x | n/a | 300 / 1200 / 1500 | 5.15 | n/a | n/a | n/a | n/a | n/a | 1.05x | 0.017 |
| route-index | 4 | memguard | performance | 3639506.85 | 0.47x | n/a | 400 / 1800 / 3500 | 13.10 | 6.12 | 3.00 | n/a | n/a | n/a | 1.08x | 0.027 |
| route-index | 4 | memguard_thread_cache | performance | 3582736.58 | 0.46x | 0.98x | 400 / 1900 / 3500 | 13.11 | 6.12 | 3.00 | n/a | n/a | n/a | 1.09x | 0.026 |
| route-index | 4 | memguard_balanced | balanced | 46820.03 | 0.01x | n/a | 20400 / 209800 / 436200 | 20.91 | 10.16 | 0.01 | n/a | n/a | n/a | 1.07x | 0.021 |
| fragmentation | 1 | system_malloc | n/a | 9038730.96 | 1.00x | n/a | 100 / 100 / 100 | 6.90 | n/a | n/a | n/a | n/a | 0 | 1.19x | 0.062 |
| fragmentation | 1 | memguard | performance | 4183400.27 | 0.46x | n/a | 200 / 200 / 200 | 13.09 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.10x | 0.030 |
| fragmentation | 1 | memguard_thread_cache | performance | 4276245.46 | 0.47x | 1.02x | 200 / 200 / 200 | 13.09 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.07x | 0.025 |
| fragmentation | 1 | memguard_balanced | balanced | 155556.07 | 0.02x | n/a | 7000 / 8000 / 9400 | 20.32 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.09x | 0.025 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
