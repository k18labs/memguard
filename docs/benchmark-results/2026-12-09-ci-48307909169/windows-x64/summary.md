# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 12873989.39 | 1.00x | n/a | 100 / 100 / 200 | 3.86 | n/a | n/a | n/a | n/a | 1.89x | 0.222 |
| pair | 1 | memguard | 6040598.86 | 0.47x | 1.00x | 200 / 200 / 300 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.03x | 0.011 |
| pair | 1 | memguard_thread_cache | 6088372.73 | 0.47x | 1.01x | 200 / 200 / 300 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.02x | 0.008 |
| pair | 4 | system_malloc | 7247164.55 | 1.00x | n/a | 200 / 400 / 7100 | 4.42 | n/a | n/a | n/a | n/a | 2.37x | 0.323 |
| pair | 4 | memguard | 5815090.30 | 0.80x | 1.00x | 500 / 1600 / 3100 | 11.42 | 5.50 | 3.00 | n/a | n/a | 1.10x | 0.031 |
| pair | 4 | memguard_thread_cache | 5878583.73 | 0.81x | 1.01x | 500 / 1700 / 3900 | 11.41 | 5.44 | 3.00 | n/a | n/a | 1.24x | 0.072 |
| churn | 1 | system_malloc | 7539914.42 | 1.00x | n/a | 100 / 200 / 200 | 3.88 | n/a | n/a | n/a | n/a | 3.42x | 0.492 |
| churn | 1 | memguard | 5763356.58 | 0.76x | 1.00x | 200 / 300 / 400 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.20x | 0.074 |
| churn | 1 | memguard_thread_cache | 6036788.19 | 0.80x | 1.05x | 200 / 300 / 400 | 11.30 | 1.38 | 0.00 | n/a | n/a | 1.43x | 0.117 |
| churn | 4 | system_malloc | 11989922.47 | 1.00x | n/a | 200 / 400 / 3600 | 4.48 | n/a | n/a | n/a | n/a | 2.45x | 0.351 |
| churn | 4 | memguard | 5399568.03 | 0.45x | 1.00x | 600 / 1700 / 2400 | 11.43 | 5.50 | 3.00 | n/a | n/a | 1.05x | 0.018 |
| churn | 4 | memguard_thread_cache | 4829383.90 | 0.40x | 0.89x | 500 / 2200 / 4300 | 11.44 | 5.50 | 3.00 | n/a | n/a | 1.08x | 0.023 |
| request-cache | 1 | system_malloc | 2008645.21 | 1.00x | n/a | 400 / 1000 / 1100 | 3.64 | n/a | n/a | n/a | n/a | 1.13x | 0.037 |
| request-cache | 1 | memguard | 1403067.67 | 0.70x | 1.00x | 600 / 1200 / 1400 | 11.29 | 1.19 | 0.00 | n/a | n/a | 1.14x | 0.041 |
| request-cache | 1 | memguard_thread_cache | 1436798.12 | 0.72x | 1.02x | 500 / 1200 / 1300 | 11.28 | 1.19 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| request-cache | 4 | system_malloc | 5674740.88 | 1.00x | n/a | 1000 / 1400 / 1500 | 3.79 | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| request-cache | 4 | memguard | 2273959.86 | 0.40x | 1.00x | 1800 / 3400 / 5500 | 11.37 | 4.75 | 3.00 | n/a | n/a | 1.12x | 0.035 |
| request-cache | 4 | memguard_thread_cache | 2331317.52 | 0.41x | 1.03x | 1800 / 3300 / 4600 | 11.37 | 4.75 | 3.00 | n/a | n/a | 1.06x | 0.017 |
| route-index | 1 | system_malloc | 1743329.59 | 1.00x | n/a | 1200 / 1700 / 1900 | 3.96 | n/a | n/a | n/a | n/a | 1.01x | 0.003 |
| route-index | 1 | memguard | 1194707.45 | 0.69x | 1.00x | 1400 / 2600 / 3300 | 11.69 | 1.62 | 0.00 | n/a | n/a | 1.04x | 0.014 |
| route-index | 1 | memguard_thread_cache | 1216870.70 | 0.70x | 1.02x | 1400 / 2600 / 3300 | 11.69 | 1.62 | 0.00 | n/a | n/a | 1.01x | 0.004 |
| route-index | 4 | system_malloc | 5071508.27 | 1.00x | n/a | 500 / 1800 / 2200 | 5.16 | n/a | n/a | n/a | n/a | 1.02x | 0.008 |
| route-index | 4 | memguard | 2298685.44 | 0.45x | 1.00x | 700 / 3000 / 5300 | 12.96 | 6.12 | 3.00 | n/a | n/a | 1.08x | 0.025 |
| route-index | 4 | memguard_thread_cache | 2266423.78 | 0.45x | 0.99x | 600 / 3100 / 5200 | 12.97 | 6.12 | 3.00 | n/a | n/a | 1.07x | 0.023 |
| fragmentation | 1 | system_malloc | 6815471.12 | 1.00x | n/a | 100 / 100 / 100 | 6.91 | n/a | n/a | n/a | n/a | 1.08x | 0.023 |
| fragmentation | 1 | memguard | 3479773.81 | 0.51x | 1.00x | 200 / 300 / 300 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 1.09x | 0.029 |
| fragmentation | 1 | memguard_thread_cache | 3463983.23 | 0.51x | 1.00x | 200 / 300 / 300 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 1.04x | 0.013 |

For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache; other allocators report `null`. The `vs uncached memguard` column compares the cached backend with the uncached backend under the same profile and workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
