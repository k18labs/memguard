# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 11787101.37 | 1.00x | 100 / 100 / 300 | 3.85 | n/a | n/a | 2.71x | 0.307 |
| pair | 1 | memguard | 4593076.40 | 0.39x | 200 / 300 / 300 | 11.27 | 1.38 | 0.00 | 1.02x | 0.006 |
| pair | 4 | system_malloc | 6760599.56 | 1.00x | 100 / 800 / 16300 | 4.38 | n/a | n/a | 1.38x | 0.121 |
| pair | 4 | memguard | 3125080.57 | 0.46x | 1000 / 2900 / 5400 | 11.39 | 5.50 | 3.00 | 1.07x | 0.022 |
| churn | 1 | system_malloc | 9851488.81 | 1.00x | 100 / 100 / 200 | 3.87 | n/a | n/a | 2.73x | 0.320 |
| churn | 1 | memguard | 4455752.15 | 0.45x | 300 / 300 / 300 | 11.27 | 1.38 | 0.00 | 1.13x | 0.038 |
| churn | 4 | system_malloc | 11019177.50 | 1.00x | 100 / 2100 / 6700 | 4.43 | n/a | n/a | 1.64x | 0.150 |
| churn | 4 | memguard | 3001162.20 | 0.27x | 1100 / 3000 / 5200 | 11.41 | 5.50 | 3.00 | 1.09x | 0.026 |
| request-cache | 1 | system_malloc | 2559901.70 | 1.00x | 300 / 800 / 800 | 3.62 | n/a | n/a | 1.01x | 0.005 |
| request-cache | 1 | memguard | 1507208.98 | 0.59x | 500 / 1100 / 1200 | 11.26 | 1.19 | 0.00 | 1.04x | 0.013 |
| request-cache | 4 | system_malloc | 6467154.94 | 1.00x | 800 / 1200 / 1600 | 3.78 | n/a | n/a | 1.37x | 0.094 |
| request-cache | 4 | memguard | 1548272.82 | 0.24x | 2500 / 5400 / 8300 | 11.34 | 4.75 | 3.00 | 1.23x | 0.061 |
| route-index | 1 | system_malloc | 2079542.50 | 1.00x | 900 / 1400 / 1600 | 3.94 | n/a | n/a | 1.01x | 0.006 |
| route-index | 1 | memguard | 1307993.15 | 0.63x | 1100 / 2300 / 3100 | 11.66 | 1.62 | 0.00 | 1.05x | 0.018 |
| route-index | 4 | system_malloc | 5788837.67 | 1.00x | 400 / 1600 / 2100 | 5.15 | n/a | n/a | 1.81x | 0.164 |
| route-index | 4 | memguard | 1762961.07 | 0.30x | 800 / 4000 / 6500 | 12.92 | 6.12 | 3.00 | 1.13x | 0.043 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
