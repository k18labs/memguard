# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Staged process RSS Δ (MiB) | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| churn | 1 | system_malloc | n/a | 8387361.92 | 1.00x | n/a | 100 / 200 / 200 | 3.88 | n/a | n/a | n/a | n/a | n/a | n/a | 2.82x | 0.358 |
| churn | 1 | memguard | performance | 5993335.41 | 0.71x | n/a | 200 / 300 / 300 | 11.42 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.20x | 0.077 |
| churn | 1 | memguard_thread_cache | performance | 6310800.62 | 0.75x | 1.05x | 200 / 300 / 300 | 11.43 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.21x | 0.061 |
| churn | 1 | memguard_balanced | balanced | 300719.95 | 0.04x | n/a | 1400 / 15600 / 16500 | 16.19 | n/a | 29.44 | 0.04 | n/a | n/a | n/a | 1.12x | 0.035 |
| churn | 4 | system_malloc | n/a | 12372103.38 | 1.00x | n/a | 100 / 400 / 2900 | 4.43 | n/a | n/a | n/a | n/a | n/a | n/a | 2.38x | 0.310 |
| churn | 4 | memguard | performance | 6006524.59 | 0.49x | n/a | 500 / 1500 / 2800 | 11.55 | n/a | 5.50 | 3.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| churn | 4 | memguard_thread_cache | performance | 5355985.58 | 0.43x | 0.89x | 500 / 1800 / 3400 | 11.56 | n/a | 5.50 | 3.00 | n/a | n/a | n/a | 1.17x | 0.053 |
| churn | 4 | memguard_balanced | balanced | 97012.22 | 0.01x | n/a | 12600 / 277900 / 545300 | 20.30 | n/a | 29.52 | 0.51 | n/a | n/a | n/a | 1.07x | 0.019 |
| fragmentation | 1 | system_malloc | n/a | 6281209.76 | 1.00x | n/a | 100 / 100 / 100 | 6.89 | 3.24 | n/a | n/a | n/a | n/a | 0 | 1.09x | 0.028 |
| fragmentation | 1 | memguard | performance | 3574173.03 | 0.57x | n/a | 200 / 300 / 300 | 13.08 | 2.90 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.05x | 0.019 |
| fragmentation | 1 | memguard_thread_cache | performance | 3619975.02 | 0.58x | 1.01x | 200 / 300 / 300 | 13.08 | 2.93 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.08x | 0.022 |
| fragmentation | 1 | memguard_balanced | balanced | 104331.31 | 0.02x | n/a | 10400 / 11900 / 14300 | 20.32 | 3.07 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.06x | 0.021 |
| pair | 1 | system_malloc | n/a | 14286122.46 | 1.00x | n/a | 100 / 100 / 200 | 3.86 | n/a | n/a | n/a | n/a | n/a | n/a | 1.64x | 0.200 |
| pair | 1 | memguard | performance | 6192027.15 | 0.43x | n/a | 200 / 200 / 300 | 11.41 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.04x | 0.013 |
| pair | 1 | memguard_thread_cache | performance | 6356996.19 | 0.44x | 1.03x | 200 / 200 / 200 | 11.42 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.008 |
| pair | 1 | memguard_balanced | balanced | 439818.72 | 0.03x | n/a | 1200 / 7900 / 9400 | 16.19 | n/a | 29.44 | 0.04 | n/a | n/a | n/a | 1.07x | 0.028 |
| pair | 4 | system_malloc | n/a | 8606777.84 | 1.00x | n/a | 100 / 400 / 6100 | 4.43 | n/a | n/a | n/a | n/a | n/a | n/a | 2.80x | 0.303 |
| pair | 4 | memguard | performance | 6301728.33 | 0.73x | n/a | 500 / 1400 / 2200 | 11.54 | n/a | 5.50 | 3.00 | n/a | n/a | n/a | 1.03x | 0.010 |
| pair | 4 | memguard_thread_cache | performance | 5717798.08 | 0.66x | 0.91x | 500 / 1800 / 4000 | 11.54 | n/a | 5.44 | 3.00 | n/a | n/a | n/a | 1.21x | 0.070 |
| pair | 4 | memguard_balanced | balanced | 103867.03 | 0.01x | n/a | 12400 / 292200 / 563700 | 20.04 | n/a | 29.44 | 0.21 | n/a | n/a | n/a | 1.04x | 0.012 |
| request-cache | 1 | system_malloc | n/a | 2009072.97 | 1.00x | n/a | 400 / 1000 / 1100 | 3.62 | n/a | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | memguard | performance | 1429772.44 | 0.71x | n/a | 600 / 1200 / 1400 | 11.40 | n/a | 1.19 | 0.00 | n/a | n/a | n/a | 1.04x | 0.012 |
| request-cache | 1 | memguard_thread_cache | performance | 1485795.79 | 0.74x | 1.04x | 500 / 1200 / 1300 | 11.40 | n/a | 1.19 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| request-cache | 1 | memguard_balanced | balanced | 146724.38 | 0.07x | n/a | 5900 / 15000 / 20100 | 11.98 | n/a | 3.62 | 0.00 | n/a | n/a | n/a | 1.03x | 0.010 |
| request-cache | 4 | system_malloc | n/a | 5502366.02 | 1.00x | n/a | 1000 / 1400 / 1500 | 3.78 | n/a | n/a | n/a | n/a | n/a | n/a | 1.03x | 0.009 |
| request-cache | 4 | memguard | performance | 2427160.90 | 0.44x | n/a | 1800 / 3200 / 4900 | 11.48 | n/a | 4.75 | 3.00 | n/a | n/a | n/a | 1.09x | 0.024 |
| request-cache | 4 | memguard_thread_cache | performance | 2448322.04 | 0.44x | 1.01x | 1700 / 3100 / 5200 | 11.48 | n/a | 4.75 | 3.00 | n/a | n/a | n/a | 1.09x | 0.025 |
| request-cache | 4 | memguard_balanced | balanced | 50380.78 | 0.01x | n/a | 51800 / 335100 / 543100 | 12.12 | n/a | 4.59 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| route-index | 1 | system_malloc | n/a | 1749566.98 | 1.00x | n/a | 1200 / 1700 / 1900 | 3.95 | n/a | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.005 |
| route-index | 1 | memguard | performance | 1240379.31 | 0.71x | n/a | 1400 / 2500 / 3300 | 11.80 | n/a | 1.62 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| route-index | 1 | memguard_thread_cache | performance | 1248938.40 | 0.71x | 1.01x | 1400 / 2600 / 3300 | 11.80 | n/a | 1.62 | 0.00 | n/a | n/a | n/a | 1.03x | 0.011 |
| route-index | 1 | memguard_balanced | balanced | 166082.89 | 0.09x | n/a | 8000 / 12900 / 15200 | 12.90 | n/a | 5.30 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| route-index | 4 | system_malloc | n/a | 5062297.90 | 1.00x | n/a | 500 / 1900 / 2300 | 5.15 | n/a | n/a | n/a | n/a | n/a | n/a | 1.30x | 0.080 |
| route-index | 4 | memguard | performance | 2336155.21 | 0.46x | n/a | 700 / 2900 / 5000 | 13.09 | n/a | 6.12 | 3.00 | n/a | n/a | n/a | 1.03x | 0.009 |
| route-index | 4 | memguard_thread_cache | performance | 2352449.93 | 0.46x | 1.01x | 600 / 2900 / 4800 | 13.08 | n/a | 6.12 | 3.00 | n/a | n/a | n/a | 1.02x | 0.009 |
| route-index | 4 | memguard_balanced | balanced | 31490.97 | 0.01x | n/a | 30000 / 309900 / 643800 | 20.90 | n/a | 10.18 | 0.01 | n/a | n/a | n/a | 1.03x | 0.009 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.

Staged process RSS delta is whole-process resident memory after 512 varied allocations are staged and half are released, minus the resident baseline before staging. It includes runtime, library, allocator metadata, and resident pages; it is not an allocator-internal fragmentation counter.