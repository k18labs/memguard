# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 19497548.18 | 1.00x | 0 / 100 / 200 | 6.39 | n/a | n/a | 2.35x | 0.229 |
| pair | 1 | memguard | 1106312.17 | 0.06x | 500 / 600 / 700 | 11.48 | 1.38 | 0.00 | 1.16x | 0.048 |
| pair | 4 | system_malloc | 22687247.78 | 1.00x | 100 / 200 / 1300 | 6.88 | n/a | n/a | 1.39x | 0.125 |
| pair | 4 | memguard | 737855.79 | 0.03x | 600 / 36500 / 209400 | 11.56 | 1.38 | 0.00 | 1.25x | 0.074 |
| churn | 1 | system_malloc | 17650225.48 | 1.00x | 0 / 100 / 100 | 6.40 | n/a | n/a | 1.56x | 0.167 |
| churn | 1 | memguard | 1050415.20 | 0.06x | 500 / 700 / 1000 | 11.49 | 1.38 | 0.00 | 1.20x | 0.057 |
| churn | 4 | system_malloc | 37196845.71 | 1.00x | 100 / 200 / 1700 | 7.02 | n/a | n/a | 1.31x | 0.090 |
| churn | 4 | memguard | 776832.30 | 0.02x | 600 / 40400 / 217900 | 11.64 | 1.38 | 0.00 | 1.06x | 0.021 |
| request-cache | 1 | system_malloc | 3359357.15 | 1.00x | 200 / 600 / 700 | 6.17 | n/a | n/a | 1.54x | 0.138 |
| request-cache | 1 | memguard | 1120812.36 | 0.33x | 700 / 1500 / 2000 | 11.49 | 1.25 | 0.00 | 1.14x | 0.044 |
| request-cache | 4 | system_malloc | 12686732.85 | 1.00x | 400 / 600 / 700 | 6.36 | n/a | n/a | 1.31x | 0.088 |
| request-cache | 4 | memguard | 1020910.28 | 0.08x | 1500 / 27800 / 125900 | 11.56 | 1.25 | 0.00 | 1.10x | 0.032 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
