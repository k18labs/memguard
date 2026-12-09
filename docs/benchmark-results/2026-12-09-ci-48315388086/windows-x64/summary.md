# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 10221656.62 | 1.00x | n/a | 100 / 100 / 200 | 3.88 | n/a | n/a | n/a | n/a | 1.92x | 0.249 |
| pair | 1 | memguard | performance | 5990983.57 | 0.59x | n/a | 200 / 200 / 300 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.04x | 0.016 |
| pair | 1 | memguard_thread_cache | performance | 6162872.39 | 0.60x | 1.03x | 200 / 200 / 300 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.09x | 0.028 |
| pair | 1 | memguard_balanced | balanced | 433018.81 | 0.04x | n/a | 1300 / 7900 / 8600 | 16.07 | 29.44 | 0.04 | n/a | n/a | 1.06x | 0.021 |
| pair | 4 | system_malloc | n/a | 7953321.95 | 1.00x | n/a | 200 / 500 / 4800 | 4.38 | n/a | n/a | n/a | n/a | 6.21x | 0.614 |
| pair | 4 | memguard | performance | 5658929.26 | 0.71x | n/a | 600 / 1700 / 3300 | 11.42 | 5.50 | 3.00 | n/a | n/a | 1.13x | 0.039 |
| pair | 4 | memguard_thread_cache | performance | 5674499.37 | 0.71x | 1.00x | 500 / 1800 / 3800 | 11.41 | 5.44 | 3.00 | n/a | n/a | 1.21x | 0.056 |
| pair | 4 | memguard_balanced | balanced | 112253.94 | 0.01x | n/a | 4000 / 286700 / 597000 | 19.95 | 29.44 | 0.23 | n/a | n/a | 1.03x | 0.011 |
| churn | 1 | system_malloc | n/a | 13212134.02 | 1.00x | n/a | 100 / 200 / 200 | 3.89 | n/a | n/a | n/a | n/a | 3.46x | 0.426 |
| churn | 1 | memguard | performance | 5893898.05 | 0.45x | n/a | 200 / 300 / 400 | 11.31 | 1.38 | 0.00 | n/a | n/a | 1.57x | 0.140 |
| churn | 1 | memguard_thread_cache | performance | 6145790.44 | 0.47x | 1.04x | 200 / 300 / 300 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.24x | 0.067 |
| churn | 1 | memguard_balanced | balanced | 296531.11 | 0.02x | n/a | 1600 / 15800 / 16500 | 16.08 | 29.44 | 0.04 | n/a | n/a | 1.14x | 0.042 |
| churn | 4 | system_malloc | n/a | 11966947.29 | 1.00x | n/a | 200 / 400 / 5000 | 4.45 | n/a | n/a | n/a | n/a | 2.24x | 0.218 |
| churn | 4 | memguard | performance | 5506763.34 | 0.46x | n/a | 600 / 1600 / 2400 | 11.44 | 5.50 | 3.00 | n/a | n/a | 1.01x | 0.004 |
| churn | 4 | memguard_thread_cache | performance | 4726838.93 | 0.39x | 0.86x | 600 / 2000 / 4200 | 11.44 | 5.50 | 3.00 | n/a | n/a | 1.20x | 0.077 |
| churn | 4 | memguard_balanced | balanced | 104175.30 | 0.01x | n/a | 9100 / 298900 / 599500 | 20.14 | 29.63 | 0.50 | n/a | n/a | 1.04x | 0.011 |
| request-cache | 1 | system_malloc | n/a | 2041457.93 | 1.00x | n/a | 400 / 1000 / 1100 | 3.62 | n/a | n/a | n/a | n/a | 1.02x | 0.007 |
| request-cache | 1 | memguard | performance | 1401746.01 | 0.69x | n/a | 600 / 1200 / 1400 | 11.28 | 1.19 | 0.00 | n/a | n/a | 1.15x | 0.042 |
| request-cache | 1 | memguard_thread_cache | performance | 1436492.66 | 0.70x | 1.02x | 500 / 1200 / 1300 | 11.28 | 1.19 | 0.00 | n/a | n/a | 1.03x | 0.010 |
| request-cache | 1 | memguard_balanced | balanced | 140969.48 | 0.07x | n/a | 6000 / 15200 / 20500 | 11.86 | 3.62 | 0.00 | n/a | n/a | 1.04x | 0.011 |
| request-cache | 4 | system_malloc | n/a | 5612207.67 | 1.00x | n/a | 1000 / 1400 / 1500 | 3.79 | n/a | n/a | n/a | n/a | 1.05x | 0.015 |
| request-cache | 4 | memguard | performance | 2322243.84 | 0.41x | n/a | 1800 / 3300 / 5000 | 11.36 | 4.75 | 3.00 | n/a | n/a | 1.15x | 0.043 |
| request-cache | 4 | memguard_thread_cache | performance | 2335346.40 | 0.42x | 1.01x | 1800 / 3300 / 5200 | 11.36 | 4.75 | 3.00 | n/a | n/a | 1.11x | 0.035 |
| request-cache | 4 | memguard_balanced | balanced | 48541.33 | 0.01x | n/a | 51300 / 343400 / 576000 | 12.01 | 4.61 | 0.00 | n/a | n/a | 1.02x | 0.008 |
| route-index | 1 | system_malloc | n/a | 1733042.18 | 1.00x | n/a | 1200 / 1700 / 2000 | 3.96 | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| route-index | 1 | memguard | performance | 1184230.78 | 0.68x | n/a | 1400 / 2700 / 3400 | 11.68 | 1.62 | 0.00 | n/a | n/a | 1.05x | 0.019 |
| route-index | 1 | memguard_thread_cache | performance | 1198803.59 | 0.69x | 1.01x | 1400 / 2700 / 3400 | 11.68 | 1.62 | 0.00 | n/a | n/a | 1.10x | 0.029 |
| route-index | 1 | memguard_balanced | balanced | 156674.86 | 0.09x | n/a | 8400 / 13300 / 16000 | 12.77 | 5.30 | 0.00 | n/a | n/a | 1.02x | 0.007 |
| route-index | 4 | system_malloc | n/a | 5015359.54 | 1.00x | n/a | 500 / 1900 / 2200 | 5.15 | n/a | n/a | n/a | n/a | 1.02x | 0.008 |
| route-index | 4 | memguard | performance | 2233482.70 | 0.45x | n/a | 700 / 3000 / 5400 | 12.95 | 6.12 | 3.00 | n/a | n/a | 1.09x | 0.028 |
| route-index | 4 | memguard_thread_cache | performance | 2230207.60 | 0.44x | 1.00x | 700 / 3100 / 5600 | 12.96 | 6.12 | 3.00 | n/a | n/a | 1.04x | 0.014 |
| route-index | 4 | memguard_balanced | balanced | 30056.85 | 0.01x | n/a | 30700 / 347300 / 727000 | 20.77 | 10.19 | 0.00 | n/a | n/a | 1.01x | 0.005 |
| fragmentation | 1 | system_malloc | n/a | 5815474.98 | 1.00x | n/a | 100 / 100 / 100 | 6.89 | n/a | n/a | n/a | n/a | 1.22x | 0.065 |
| fragmentation | 1 | memguard | performance | 3045948.13 | 0.52x | n/a | 200 / 300 / 400 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 1.15x | 0.046 |
| fragmentation | 1 | memguard_thread_cache | performance | 3034855.31 | 0.52x | 1.00x | 200 / 300 / 400 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 1.16x | 0.048 |
| fragmentation | 1 | memguard_balanced | balanced | 96706.80 | 0.02x | n/a | 11200 / 12900 / 18600 | 16.57 | 49.99 | 0.34 | 0.23 | 0.00 | 1.13x | 0.036 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
