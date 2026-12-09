# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 13309642.17 | 1.00x | 100 / 100 / 200 | 3.86 | n/a | n/a | 1.98x | 0.272 |
| pair | 1 | memguard | 1276677.78 | 0.10x | 500 / 600 / 700 | 8.93 | 1.38 | 0.00 | 1.15x | 0.043 |
| pair | 4 | system_malloc | 9615754.45 | 1.00x | 100 / 300 / 5500 | 4.41 | n/a | n/a | 2.02x | 0.290 |
| pair | 4 | memguard | 497049.48 | 0.05x | 700 / 49200 / 268700 | 8.99 | 1.38 | 0.00 | 1.14x | 0.044 |
| churn | 1 | system_malloc | 6182074.46 | 1.00x | 100 / 100 / 200 | 3.86 | n/a | n/a | 3.60x | 0.552 |
| churn | 1 | memguard | 821708.22 | 0.13x | 500 / 900 / 1000 | 8.93 | 1.38 | 0.00 | 1.11x | 0.037 |
| churn | 4 | system_malloc | 24597749.92 | 1.00x | 100 / 300 / 2500 | 4.42 | n/a | n/a | 2.24x | 0.270 |
| churn | 4 | memguard | 483931.42 | 0.02x | 700 / 47600 / 246300 | 9.07 | 1.38 | 0.00 | 1.08x | 0.028 |
| request-cache | 1 | system_malloc | 2532402.08 | 1.00x | 300 / 800 / 900 | 3.62 | n/a | n/a | 1.02x | 0.005 |
| request-cache | 1 | memguard | 913585.75 | 0.36x | 1000 / 1900 / 2000 | 8.91 | 1.19 | 0.00 | 1.04x | 0.013 |
| request-cache | 4 | system_malloc | 6917782.16 | 1.00x | 800 / 1100 / 1300 | 3.77 | n/a | n/a | 1.01x | 0.004 |
| request-cache | 4 | memguard | 707566.86 | 0.10x | 1900 / 18000 / 177900 | 8.97 | 1.19 | 0.00 | 1.03x | 0.011 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
