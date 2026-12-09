# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 10633772.86 | 1.00x | 100 / 100 / 200 | 3.85 | n/a | n/a | 2.54x | 0.290 |
| pair | 1 | memguard | 5945798.10 | 0.56x | 200 / 200 / 300 | 11.27 | 1.38 | 0.00 | 1.57x | 0.132 |
| pair | 4 | system_malloc | 7024438.90 | 1.00x | 100 / 500 / 6300 | 4.37 | n/a | n/a | 2.73x | 0.305 |
| pair | 4 | memguard | 5340568.02 | 0.76x | 600 / 1800 / 3500 | 11.39 | 5.50 | 3.00 | 1.06x | 0.020 |
| churn | 1 | system_malloc | 5738205.84 | 1.00x | 100 / 200 / 200 | 3.87 | n/a | n/a | 2.71x | 0.366 |
| churn | 1 | memguard | 5873232.16 | 1.02x | 200 / 300 / 400 | 11.27 | 1.38 | 0.00 | 1.59x | 0.136 |
| churn | 4 | system_malloc | 14278931.79 | 1.00x | 100 / 400 / 2100 | 4.41 | n/a | n/a | 2.15x | 0.219 |
| churn | 4 | memguard | 5096440.58 | 0.36x | 600 / 1700 / 2700 | 11.41 | 5.50 | 3.00 | 1.04x | 0.013 |
| request-cache | 1 | system_malloc | 2042425.26 | 1.00x | 400 / 1000 / 1100 | 3.62 | n/a | n/a | 1.03x | 0.008 |
| request-cache | 1 | memguard | 1410632.22 | 0.69x | 600 / 1200 / 1400 | 11.25 | 1.19 | 0.00 | 1.02x | 0.006 |
| request-cache | 4 | system_malloc | 5067267.98 | 1.00x | 1000 / 1400 / 1800 | 3.76 | n/a | n/a | 1.23x | 0.086 |
| request-cache | 4 | memguard | 2250364.28 | 0.44x | 1900 / 3500 / 4800 | 11.34 | 4.75 | 3.00 | 1.05x | 0.020 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
