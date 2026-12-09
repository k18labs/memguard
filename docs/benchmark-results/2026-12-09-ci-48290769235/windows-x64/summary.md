# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 13915463.56 | 1.00x | 100 / 100 / 200 | 3.86 | n/a | n/a | n/a | n/a | 2.22x | 0.307 |
| pair | 1 | memguard | 6932889.63 | 0.50x | 200 / 200 / 300 | 11.27 | 1.38 | 0.00 | n/a | n/a | 1.22x | 0.064 |
| pair | 4 | system_malloc | 9407780.23 | 1.00x | 100 / 300 / 9000 | 4.40 | n/a | n/a | n/a | n/a | 1.96x | 0.256 |
| pair | 4 | memguard | 7385449.37 | 0.79x | 500 / 1300 / 2600 | 11.41 | 5.50 | 3.00 | n/a | n/a | 1.08x | 0.026 |
| churn | 1 | system_malloc | 9638786.48 | 1.00x | 100 / 100 / 200 | 3.88 | n/a | n/a | n/a | n/a | 3.86x | 0.502 |
| churn | 1 | memguard | 7248766.80 | 0.75x | 200 / 300 / 300 | 11.28 | 1.38 | 0.00 | n/a | n/a | 1.40x | 0.140 |
| churn | 4 | system_malloc | 16946208.50 | 1.00x | 100 / 400 / 2900 | 4.47 | n/a | n/a | n/a | n/a | 3.14x | 0.348 |
| churn | 4 | memguard | 6787616.33 | 0.40x | 500 / 1300 / 2100 | 11.42 | 5.50 | 3.00 | n/a | n/a | 1.04x | 0.013 |
| request-cache | 1 | system_malloc | 1726805.55 | 1.00x | 400 / 1000 / 1100 | 3.63 | n/a | n/a | n/a | n/a | 1.46x | 0.180 |
| request-cache | 1 | memguard | 1741347.25 | 1.01x | 400 / 1000 / 1100 | 11.26 | 1.19 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| request-cache | 4 | system_malloc | 6956376.56 | 1.00x | 800 / 1100 / 1300 | 3.79 | n/a | n/a | n/a | n/a | 1.22x | 0.063 |
| request-cache | 4 | memguard | 2869835.73 | 0.41x | 1500 / 2900 / 4400 | 11.34 | 4.75 | 3.00 | n/a | n/a | 1.08x | 0.030 |
| route-index | 1 | system_malloc | 2096458.03 | 1.00x | 1000 / 1500 / 1700 | 3.95 | n/a | n/a | n/a | n/a | 1.11x | 0.034 |
| route-index | 1 | memguard | 1496166.07 | 0.71x | 1100 / 2100 / 2700 | 11.66 | 1.62 | 0.00 | n/a | n/a | 1.03x | 0.011 |
| route-index | 4 | system_malloc | 6189267.81 | 1.00x | 400 / 1500 / 1900 | 5.13 | n/a | n/a | n/a | n/a | 1.27x | 0.075 |
| route-index | 4 | memguard | 2870985.11 | 0.46x | 500 / 2500 / 4200 | 12.95 | 6.12 | 3.00 | n/a | n/a | 1.10x | 0.028 |
| fragmentation | 1 | system_malloc | 8021497.61 | 1.00x | 100 / 100 / 100 | 6.88 | n/a | n/a | n/a | n/a | 1.08x | 0.027 |
| fragmentation | 1 | memguard | 4048009.39 | 0.50x | 200 / 200 / 300 | 12.95 | 5.00 | 4.00 | 2.49 | 0.03 | 1.05x | 0.015 |

For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard; other allocators report `null`. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
