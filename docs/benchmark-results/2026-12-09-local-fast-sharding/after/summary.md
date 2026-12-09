# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 16676533.62 | 1.00x | 0 / 100 / 200 | 6.39 | n/a | n/a | 1.93x | 0.280 |
| pair | 1 | memguard | 1717584.46 | 0.10x | 200 / 600 / 800 | 13.16 | 1.38 | 0.00 | 1.46x | 0.106 |
| pair | 4 | system_malloc | 18967458.95 | 1.00x | 100 / 200 / 4000 | 6.92 | n/a | n/a | 1.74x | 0.174 |
| pair | 4 | memguard | 869475.91 | 0.05x | 200 / 34500 / 113400 | 13.34 | 2.50 | 0.00 | 1.24x | 0.077 |
| churn | 1 | system_malloc | 15882721.98 | 1.00x | 0 / 100 / 100 | 6.41 | n/a | n/a | 2.28x | 0.209 |
| churn | 1 | memguard | 1427940.08 | 0.09x | 200 / 600 / 800 | 13.17 | 1.38 | 0.00 | 1.35x | 0.084 |
| churn | 4 | system_malloc | 33052797.71 | 1.00x | 100 / 200 / 1200 | 7.00 | n/a | n/a | 1.88x | 0.229 |
| churn | 4 | memguard | 917159.94 | 0.03x | 300 / 31000 / 117100 | 13.40 | 2.50 | 0.00 | 1.16x | 0.045 |
| request-cache | 1 | system_malloc | 3430061.06 | 1.00x | 200 / 600 / 700 | 6.17 | n/a | n/a | 1.10x | 0.030 |
| request-cache | 1 | memguard | 2448495.89 | 0.71x | 300 / 700 / 800 | 13.16 | 1.25 | 0.00 | 1.31x | 0.081 |
| request-cache | 4 | system_malloc | 12600568.29 | 1.00x | 400 / 600 / 700 | 6.35 | n/a | n/a | 1.19x | 0.052 |
| request-cache | 4 | memguard | 5040132.05 | 0.40x | 800 / 1700 / 7100 | 13.26 | 2.00 | 0.00 | 1.30x | 0.077 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
