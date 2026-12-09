# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 10182780.92 | 1.00x | 100 / 200 / 200 | 3.84 | n/a | n/a | 2.07x | 0.256 |
| pair | 1 | memguard | 1424106.85 | 0.14x | 200 / 700 / 700 | 10.59 | 1.38 | 0.00 | 1.07x | 0.031 |
| pair | 4 | system_malloc | 7820335.61 | 1.00x | 100 / 400 / 5000 | 4.34 | n/a | n/a | 3.64x | 0.407 |
| pair | 4 | memguard | 312237.46 | 0.04x | 500 / 104300 / 274100 | 10.73 | 2.50 | 0.00 | 1.06x | 0.017 |
| churn | 1 | system_malloc | 7511793.52 | 1.00x | 100 / 200 / 200 | 3.86 | n/a | n/a | 3.26x | 0.441 |
| churn | 1 | memguard | 760505.14 | 0.10x | 300 / 1000 / 1100 | 10.59 | 1.38 | 0.00 | 1.20x | 0.057 |
| churn | 4 | system_malloc | 14066601.84 | 1.00x | 100 / 400 / 3800 | 4.44 | n/a | n/a | 2.37x | 0.308 |
| churn | 4 | memguard | 304853.14 | 0.02x | 500 / 93400 / 275900 | 10.82 | 2.50 | 0.00 | 1.09x | 0.028 |
| request-cache | 1 | system_malloc | 2039692.41 | 1.00x | 400 / 1000 / 1100 | 3.61 | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | memguard | 1435750.18 | 0.70x | 500 / 1200 / 1300 | 10.58 | 1.19 | 0.00 | 1.03x | 0.010 |
| request-cache | 4 | system_malloc | 5603889.10 | 1.00x | 1000 / 1400 / 1700 | 3.75 | n/a | n/a | 1.22x | 0.081 |
| request-cache | 4 | memguard | 2359169.38 | 0.42x | 1800 / 3300 / 5000 | 10.66 | 1.75 | 0.00 | 1.08x | 0.025 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
