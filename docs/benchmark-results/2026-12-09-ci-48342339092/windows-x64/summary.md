# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 10564849.69 | 1.00x | n/a | 100 / 100 / 300 | 3.86 | n/a | n/a | n/a | n/a | n/a | 1.61x | 0.190 |
| pair | 1 | memguard | performance | 5999664.02 | 0.57x | n/a | 200 / 200 / 300 | 11.29 | 1.38 | 0.00 | n/a | n/a | n/a | 1.05x | 0.016 |
| pair | 1 | memguard_thread_cache | performance | 6126587.55 | 0.58x | 1.02x | 200 / 200 / 300 | 11.29 | 1.38 | 0.00 | n/a | n/a | n/a | 1.04x | 0.013 |
| pair | 1 | memguard_balanced | balanced | 441763.72 | 0.04x | n/a | 1200 / 7900 / 8800 | 16.07 | 29.44 | 0.04 | n/a | n/a | n/a | 1.04x | 0.013 |
| pair | 4 | system_malloc | n/a | 7671300.13 | 1.00x | n/a | 100 / 400 / 3300 | 4.43 | n/a | n/a | n/a | n/a | n/a | 3.91x | 0.526 |
| pair | 4 | memguard | performance | 5817623.33 | 0.76x | n/a | 500 / 1600 / 2500 | 11.42 | 5.50 | 3.00 | n/a | n/a | n/a | 1.06x | 0.020 |
| pair | 4 | memguard_thread_cache | performance | 5579897.86 | 0.73x | 0.96x | 500 / 1700 / 4100 | 11.42 | 5.44 | 3.00 | n/a | n/a | n/a | 1.16x | 0.048 |
| pair | 4 | memguard_balanced | balanced | 112173.17 | 0.01x | n/a | 3800 / 272500 / 614200 | 19.87 | 29.44 | 0.23 | n/a | n/a | n/a | 1.02x | 0.007 |
| churn | 1 | system_malloc | n/a | 8377840.61 | 1.00x | n/a | 100 / 200 / 200 | 3.88 | n/a | n/a | n/a | n/a | n/a | 2.94x | 0.380 |
| churn | 1 | memguard | performance | 5757019.25 | 0.69x | n/a | 200 / 300 / 400 | 11.30 | 1.38 | 0.00 | n/a | n/a | n/a | 1.24x | 0.078 |
| churn | 1 | memguard_thread_cache | performance | 5919401.43 | 0.71x | 1.03x | 200 / 300 / 400 | 11.30 | 1.38 | 0.00 | n/a | n/a | n/a | 1.24x | 0.094 |
| churn | 1 | memguard_balanced | balanced | 311319.71 | 0.04x | n/a | 1400 / 12300 / 16200 | 16.07 | 29.44 | 0.04 | n/a | n/a | n/a | 1.10x | 0.027 |
| churn | 4 | system_malloc | n/a | 11586008.74 | 1.00x | n/a | 200 / 400 / 3000 | 4.43 | n/a | n/a | n/a | n/a | n/a | 2.50x | 0.315 |
| churn | 4 | memguard | performance | 5537217.37 | 0.48x | n/a | 600 / 1600 / 3100 | 11.43 | 5.50 | 3.00 | n/a | n/a | n/a | 1.05x | 0.017 |
| churn | 4 | memguard_thread_cache | performance | 4812504.81 | 0.42x | 0.87x | 600 / 1900 / 4000 | 11.43 | 5.50 | 3.00 | n/a | n/a | n/a | 1.19x | 0.057 |
| churn | 4 | memguard_balanced | balanced | 106657.42 | 0.01x | n/a | 7000 / 291100 / 630800 | 20.15 | 29.68 | 0.47 | n/a | n/a | n/a | 1.02x | 0.006 |
| request-cache | 1 | system_malloc | n/a | 2028932.58 | 1.00x | n/a | 400 / 1000 / 1100 | 3.63 | n/a | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| request-cache | 1 | memguard | performance | 1418773.78 | 0.70x | n/a | 500 / 1200 / 1300 | 11.29 | 1.19 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | memguard_thread_cache | performance | 1447224.08 | 0.71x | 1.02x | 500 / 1200 / 1300 | 11.28 | 1.19 | 0.00 | n/a | n/a | n/a | 1.02x | 0.005 |
| request-cache | 1 | memguard_balanced | balanced | 145287.93 | 0.07x | n/a | 5900 / 15000 / 20100 | 11.85 | 3.62 | 0.00 | n/a | n/a | n/a | 1.02x | 0.005 |
| request-cache | 4 | system_malloc | n/a | 5629220.16 | 1.00x | n/a | 1000 / 1400 / 1500 | 3.79 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 4 | memguard | performance | 2353021.46 | 0.42x | n/a | 1800 / 3300 / 4900 | 11.36 | 4.75 | 3.00 | n/a | n/a | n/a | 1.06x | 0.019 |
| request-cache | 4 | memguard_thread_cache | performance | 2361869.04 | 0.42x | 1.00x | 1800 / 3200 / 5000 | 11.36 | 4.75 | 3.00 | n/a | n/a | n/a | 1.14x | 0.040 |
| request-cache | 4 | memguard_balanced | balanced | 49911.98 | 0.01x | n/a | 52600 / 333800 / 585000 | 12.02 | 4.61 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| route-index | 1 | system_malloc | n/a | 1752003.85 | 1.00x | n/a | 1200 / 1700 / 1900 | 3.96 | n/a | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 1 | memguard | performance | 1233920.47 | 0.70x | n/a | 1400 / 2500 / 3200 | 11.69 | 1.62 | 0.00 | n/a | n/a | n/a | 1.04x | 0.011 |
| route-index | 1 | memguard_thread_cache | performance | 1223458.60 | 0.70x | 0.99x | 1400 / 2600 / 3300 | 11.68 | 1.62 | 0.00 | n/a | n/a | n/a | 1.02x | 0.008 |
| route-index | 1 | memguard_balanced | balanced | 163455.98 | 0.09x | n/a | 8100 / 13000 / 15400 | 12.79 | 5.30 | 0.00 | n/a | n/a | n/a | 1.03x | 0.007 |
| route-index | 4 | system_malloc | n/a | 4984765.31 | 1.00x | n/a | 500 / 1800 / 2200 | 5.09 | n/a | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 4 | memguard | performance | 2307423.85 | 0.46x | n/a | 700 / 2900 / 4900 | 12.96 | 6.12 | 3.00 | n/a | n/a | n/a | 1.09x | 0.025 |
| route-index | 4 | memguard_thread_cache | performance | 2301661.51 | 0.46x | 1.00x | 700 / 3000 / 4900 | 12.98 | 6.12 | 3.00 | n/a | n/a | n/a | 1.04x | 0.013 |
| route-index | 4 | memguard_balanced | balanced | 31750.75 | 0.01x | n/a | 29700 / 314600 / 612000 | 20.80 | 9.97 | 0.02 | n/a | n/a | n/a | 1.01x | 0.004 |
| fragmentation | 1 | system_malloc | n/a | 7032101.54 | 1.00x | n/a | 100 / 100 / 100 | 6.91 | n/a | n/a | n/a | n/a | 0 | 1.16x | 0.058 |
| fragmentation | 1 | memguard | performance | 3424364.35 | 0.49x | n/a | 200 / 300 / 300 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.09x | 0.032 |
| fragmentation | 1 | memguard_thread_cache | performance | 3554228.64 | 0.51x | 1.04x | 200 / 300 / 300 | 12.96 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.06x | 0.022 |
| fragmentation | 1 | memguard_balanced | balanced | 102615.41 | 0.01x | n/a | 10500 / 11900 / 14100 | 20.19 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.06x | 0.025 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
