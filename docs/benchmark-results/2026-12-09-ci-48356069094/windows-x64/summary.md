# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 13402041.13 | 1.00x | n/a | 100 / 100 / 200 | 3.86 | n/a | n/a | n/a | n/a | n/a | 1.74x | 0.228 |
| pair | 1 | memguard | performance | 7710129.95 | 0.58x | n/a | 100 / 200 / 200 | 11.41 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.005 |
| pair | 1 | memguard_thread_cache | performance | 7829657.96 | 0.58x | 1.02x | 100 / 200 / 200 | 11.41 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| pair | 1 | memguard_balanced | balanced | 581767.41 | 0.04x | n/a | 1000 / 6300 / 7500 | 16.18 | 29.44 | 0.04 | n/a | n/a | n/a | 1.06x | 0.017 |
| pair | 4 | system_malloc | n/a | 9739967.23 | 1.00x | n/a | 100 / 400 / 5200 | 4.36 | n/a | n/a | n/a | n/a | n/a | 1.85x | 0.228 |
| pair | 4 | memguard | performance | 8111525.36 | 0.83x | n/a | 400 / 1100 / 2100 | 11.54 | 5.50 | 3.00 | n/a | n/a | n/a | 1.05x | 0.017 |
| pair | 4 | memguard_thread_cache | performance | 7635139.58 | 0.78x | 0.94x | 400 / 1100 / 3500 | 11.53 | 5.44 | 3.00 | n/a | n/a | n/a | 1.13x | 0.039 |
| pair | 4 | memguard_balanced | balanced | 225351.67 | 0.02x | n/a | 1900 / 121600 / 520400 | 20.11 | 29.50 | 0.21 | n/a | n/a | n/a | 1.01x | 0.005 |
| churn | 1 | system_malloc | n/a | 12863804.47 | 1.00x | n/a | 100 / 100 / 200 | 3.87 | n/a | n/a | n/a | n/a | n/a | 3.28x | 0.424 |
| churn | 1 | memguard | performance | 7461823.45 | 0.58x | n/a | 200 / 200 / 300 | 11.42 | 1.38 | 0.00 | n/a | n/a | n/a | 1.23x | 0.064 |
| churn | 1 | memguard_thread_cache | performance | 7532048.87 | 0.59x | 1.01x | 200 / 200 / 300 | 11.41 | 1.38 | 0.00 | n/a | n/a | n/a | 1.39x | 0.104 |
| churn | 1 | memguard_balanced | balanced | 393027.84 | 0.03x | n/a | 1100 / 11700 / 12500 | 16.19 | 29.44 | 0.04 | n/a | n/a | n/a | 1.08x | 0.027 |
| churn | 4 | system_malloc | n/a | 26450128.28 | 1.00x | n/a | 100 / 300 / 1800 | 4.47 | n/a | n/a | n/a | n/a | n/a | 2.16x | 0.242 |
| churn | 4 | memguard | performance | 7531899.95 | 0.28x | n/a | 400 / 1200 / 2300 | 11.55 | 5.50 | 3.00 | n/a | n/a | n/a | 1.03x | 0.009 |
| churn | 4 | memguard_thread_cache | performance | 6707521.06 | 0.25x | 0.89x | 400 / 1400 / 2700 | 11.55 | 5.50 | 3.00 | n/a | n/a | n/a | 1.18x | 0.054 |
| churn | 4 | memguard_balanced | balanced | 233681.38 | 0.01x | n/a | 1900 / 83000 / 562700 | 20.36 | 29.59 | 0.48 | n/a | n/a | n/a | 1.03x | 0.008 |
| request-cache | 1 | system_malloc | n/a | 2470319.12 | 1.00x | n/a | 300 / 800 / 900 | 3.62 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | memguard | performance | 1772201.25 | 0.72x | n/a | 400 / 1000 / 1100 | 11.40 | 1.19 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| request-cache | 1 | memguard_thread_cache | performance | 1806802.25 | 0.73x | 1.02x | 400 / 1000 / 1200 | 11.40 | 1.19 | 0.00 | n/a | n/a | n/a | 1.15x | 0.053 |
| request-cache | 1 | memguard_balanced | balanced | 167912.30 | 0.07x | n/a | 5100 / 13100 / 17700 | 11.98 | 3.62 | 0.00 | n/a | n/a | n/a | 1.01x | 0.005 |
| request-cache | 4 | system_malloc | n/a | 6891442.55 | 1.00x | n/a | 800 / 1200 / 1400 | 3.78 | n/a | n/a | n/a | n/a | n/a | 1.26x | 0.087 |
| request-cache | 4 | memguard | performance | 2995594.98 | 0.43x | n/a | 1400 / 2700 / 4400 | 11.48 | 4.75 | 3.00 | n/a | n/a | n/a | 1.13x | 0.037 |
| request-cache | 4 | memguard_thread_cache | performance | 3008314.98 | 0.44x | 1.00x | 1400 / 2800 / 4500 | 11.48 | 4.75 | 3.00 | n/a | n/a | n/a | 1.11x | 0.032 |
| request-cache | 4 | memguard_balanced | balanced | 86067.04 | 0.01x | n/a | 12500 / 237100 / 639600 | 12.13 | 4.62 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| route-index | 1 | system_malloc | n/a | 2060666.01 | 1.00x | n/a | 1000 / 1500 / 1700 | 3.95 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.003 |
| route-index | 1 | memguard | performance | 1486303.71 | 0.72x | n/a | 1200 / 2200 / 2800 | 11.80 | 1.62 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| route-index | 1 | memguard_thread_cache | performance | 1471280.60 | 0.71x | 0.99x | 1200 / 2200 / 2800 | 11.80 | 1.62 | 0.00 | n/a | n/a | n/a | 1.01x | 0.005 |
| route-index | 1 | memguard_balanced | balanced | 190472.93 | 0.09x | n/a | 7000 / 11300 / 13400 | 12.90 | 5.30 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| route-index | 4 | system_malloc | n/a | 6123886.22 | 1.00x | n/a | 400 / 1600 / 1900 | 5.12 | n/a | n/a | n/a | n/a | n/a | 1.06x | 0.019 |
| route-index | 4 | memguard | performance | 2924254.50 | 0.48x | n/a | 500 / 2500 / 4100 | 13.08 | 6.12 | 3.00 | n/a | n/a | n/a | 1.08x | 0.026 |
| route-index | 4 | memguard_thread_cache | performance | 2900589.54 | 0.47x | 0.99x | 500 / 2500 / 4200 | 13.10 | 6.12 | 3.00 | n/a | n/a | n/a | 1.03x | 0.008 |
| route-index | 4 | memguard_balanced | balanced | 44715.11 | 0.01x | n/a | 20300 / 224900 / 525800 | 20.89 | 9.52 | 0.01 | n/a | n/a | n/a | 1.09x | 0.032 |
| fragmentation | 1 | system_malloc | n/a | 7716049.38 | 1.00x | n/a | 100 / 100 / 100 | 6.90 | n/a | n/a | n/a | n/a | 0 | 1.62x | 0.133 |
| fragmentation | 1 | memguard | performance | 3957418.18 | 0.51x | n/a | 200 / 200 / 300 | 13.09 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.12x | 0.037 |
| fragmentation | 1 | memguard_thread_cache | performance | 4073734.60 | 0.53x | 1.03x | 200 / 200 / 300 | 13.09 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.08x | 0.030 |
| fragmentation | 1 | memguard_balanced | balanced | 127346.84 | 0.02x | n/a | 8600 / 9500 / 12200 | 20.32 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.04x | 0.011 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
