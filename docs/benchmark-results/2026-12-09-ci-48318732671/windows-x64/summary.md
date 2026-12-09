# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 9196628.52 | 1.00x | n/a | 100 / 200 / 300 | 3.85 | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.083 |
| pair | 1 | memguard | performance | 5572256.85 | 0.61x | n/a | 200 / 300 / 400 | 11.29 | 1.38 | 0.00 | n/a | n/a | n/a | 1.12x | 0.041 |
| pair | 1 | memguard_thread_cache | performance | 5987450.30 | 0.65x | 1.07x | 200 / 300 / 300 | 11.29 | 1.38 | 0.00 | n/a | n/a | n/a | 1.18x | 0.053 |
| pair | 1 | memguard_balanced | balanced | 389507.22 | 0.04x | n/a | 1600 / 8500 / 10300 | 16.06 | 29.44 | 0.04 | n/a | n/a | n/a | 1.05x | 0.017 |
| pair | 4 | system_malloc | n/a | 7133195.48 | 1.00x | n/a | 200 / 500 / 2900 | 4.38 | n/a | n/a | n/a | n/a | n/a | 5.79x | 0.609 |
| pair | 4 | memguard | performance | 5184537.12 | 0.73x | n/a | 600 / 1800 / 3200 | 11.41 | 5.50 | 3.00 | n/a | n/a | n/a | 1.10x | 0.040 |
| pair | 4 | memguard_thread_cache | performance | 5227138.78 | 0.73x | 1.01x | 500 / 1900 / 4500 | 11.41 | 5.44 | 3.00 | n/a | n/a | n/a | 1.38x | 0.099 |
| pair | 4 | memguard_balanced | balanced | 107346.75 | 0.02x | n/a | 4300 / 310600 / 645200 | 19.94 | 29.51 | 0.27 | n/a | n/a | n/a | 1.10x | 0.037 |
| churn | 1 | system_malloc | n/a | 6780879.28 | 1.00x | n/a | 100 / 200 / 300 | 3.89 | n/a | n/a | n/a | n/a | n/a | 3.55x | 0.418 |
| churn | 1 | memguard | performance | 4835870.55 | 0.71x | n/a | 200 / 400 / 500 | 11.30 | 1.38 | 0.00 | n/a | n/a | n/a | 1.87x | 0.210 |
| churn | 1 | memguard_thread_cache | performance | 3514919.96 | 0.52x | 0.73x | 300 / 400 / 500 | 11.30 | 1.38 | 0.00 | n/a | n/a | n/a | 3.27x | 0.317 |
| churn | 1 | memguard_balanced | balanced | 253001.52 | 0.04x | n/a | 1900 / 17000 / 26900 | 16.07 | 29.44 | 0.04 | n/a | n/a | n/a | 1.84x | 0.166 |
| churn | 4 | system_malloc | n/a | 19716234.10 | 1.00x | n/a | 100 / 400 / 2600 | 4.44 | n/a | n/a | n/a | n/a | n/a | 2.90x | 0.304 |
| churn | 4 | memguard | performance | 5480431.78 | 0.28x | n/a | 600 / 1600 / 2800 | 11.44 | 5.50 | 3.00 | n/a | n/a | n/a | 1.04x | 0.014 |
| churn | 4 | memguard_thread_cache | performance | 4793728.84 | 0.24x | 0.87x | 600 / 2100 / 4200 | 11.44 | 5.50 | 3.00 | n/a | n/a | n/a | 1.15x | 0.044 |
| churn | 4 | memguard_balanced | balanced | 100562.21 | 0.01x | n/a | 8500 / 288200 / 624200 | 20.22 | 29.53 | 0.46 | n/a | n/a | n/a | 1.03x | 0.011 |
| request-cache | 1 | system_malloc | n/a | 1964065.46 | 1.00x | n/a | 400 / 1000 / 1100 | 3.63 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| request-cache | 1 | memguard | performance | 1341579.58 | 0.68x | n/a | 600 / 1300 / 1500 | 11.29 | 1.19 | 0.00 | n/a | n/a | n/a | 1.07x | 0.023 |
| request-cache | 1 | memguard_thread_cache | performance | 1384255.48 | 0.70x | 1.03x | 600 / 1200 / 1400 | 11.29 | 1.19 | 0.00 | n/a | n/a | n/a | 1.08x | 0.029 |
| request-cache | 1 | memguard_balanced | balanced | 136911.66 | 0.07x | n/a | 6200 / 15500 / 20900 | 11.86 | 3.62 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| request-cache | 4 | system_malloc | n/a | 5414536.95 | 1.00x | n/a | 1000 / 1400 / 1700 | 3.79 | n/a | n/a | n/a | n/a | n/a | 1.22x | 0.062 |
| request-cache | 4 | memguard | performance | 2264444.04 | 0.42x | n/a | 1900 / 3500 / 5400 | 11.36 | 4.75 | 3.00 | n/a | n/a | n/a | 1.18x | 0.050 |
| request-cache | 4 | memguard_thread_cache | performance | 2317862.37 | 0.43x | 1.02x | 1800 / 3400 / 5300 | 11.37 | 4.75 | 3.00 | n/a | n/a | n/a | 1.13x | 0.038 |
| request-cache | 4 | memguard_balanced | balanced | 47863.82 | 0.01x | n/a | 54600 / 344600 / 574900 | 12.03 | 4.64 | 0.00 | n/a | n/a | n/a | 1.01x | 0.006 |
| route-index | 1 | system_malloc | n/a | 1714971.70 | 1.00x | n/a | 1200 / 1700 / 2000 | 3.96 | n/a | n/a | n/a | n/a | n/a | 1.03x | 0.009 |
| route-index | 1 | memguard | performance | 1184911.34 | 0.69x | n/a | 1400 / 2600 / 3400 | 11.69 | 1.62 | 0.00 | n/a | n/a | n/a | 1.05x | 0.015 |
| route-index | 1 | memguard_thread_cache | performance | 1179147.95 | 0.69x | 1.00x | 1400 / 2700 / 3400 | 11.69 | 1.62 | 0.00 | n/a | n/a | n/a | 1.07x | 0.021 |
| route-index | 1 | memguard_balanced | balanced | 157726.84 | 0.09x | n/a | 8400 / 13300 / 16100 | 12.79 | 5.30 | 0.00 | n/a | n/a | n/a | 1.03x | 0.010 |
| route-index | 4 | system_malloc | n/a | 5010490.71 | 1.00x | n/a | 500 / 1900 / 2300 | 5.14 | n/a | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 4 | memguard | performance | 2277074.41 | 0.45x | n/a | 700 / 2900 / 5200 | 12.96 | 6.12 | 3.00 | n/a | n/a | n/a | 1.14x | 0.050 |
| route-index | 4 | memguard_thread_cache | performance | 2254842.27 | 0.45x | 0.99x | 600 / 3100 / 5300 | 12.97 | 6.12 | 3.00 | n/a | n/a | n/a | 1.06x | 0.020 |
| route-index | 4 | memguard_balanced | balanced | 30552.56 | 0.01x | n/a | 30000 / 326200 / 702400 | 20.79 | 10.08 | 0.00 | n/a | n/a | n/a | 1.04x | 0.013 |
| fragmentation | 1 | system_malloc | n/a | 6051254.12 | 1.00x | n/a | 100 / 100 / 100 | 6.90 | n/a | n/a | n/a | n/a | 0 | 1.16x | 0.047 |
| fragmentation | 1 | memguard | performance | 3110468.28 | 0.51x | n/a | 200 / 300 / 400 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.26x | 0.070 |
| fragmentation | 1 | memguard_thread_cache | performance | 2939576.99 | 0.49x | 0.95x | 200 / 300 / 400 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.20x | 0.064 |
| fragmentation | 1 | memguard_balanced | balanced | 96004.12 | 0.02x | n/a | 11400 / 13100 / 15400 | 20.19 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.07x | 0.021 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
