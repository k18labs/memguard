# Native Windows allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 10906314.76 | 1.00x | 100 / 100 / 300 | 3.84 | n/a | n/a | 1.75x | 0.195 |
| pair | 1 | memguard | 5826521.16 | 0.53x | 200 / 200 / 300 | 21.10 | 1.38 | 0.00 | 1.03x | 0.009 |
| pair | 4 | system_malloc | 8400211.27 | 1.00x | 100 / 400 / 3000 | 4.43 | n/a | n/a | 1.77x | 0.189 |
| pair | 4 | memguard | 5438902.43 | 0.65x | 600 / 1700 / 3000 | 21.22 | 5.50 | 3.00 | 1.06x | 0.016 |
| churn | 1 | system_malloc | 7359164.00 | 1.00x | 100 / 200 / 200 | 3.86 | n/a | n/a | 1.86x | 0.226 |
| churn | 1 | memguard | 4832727.23 | 0.66x | 200 / 400 / 400 | 21.10 | 1.38 | 0.00 | 1.58x | 0.163 |
| churn | 4 | system_malloc | 11138291.64 | 1.00x | 100 / 400 / 4200 | 4.38 | n/a | n/a | 2.95x | 0.400 |
| churn | 4 | memguard | 5193486.59 | 0.47x | 600 / 1700 / 2400 | 21.24 | 5.50 | 3.00 | 1.02x | 0.008 |
| request-cache | 1 | system_malloc | 2032974.85 | 1.00x | 500 / 1100 / 1400 | 3.61 | n/a | n/a | 1.52x | 0.164 |
| request-cache | 1 | memguard | 1400799.58 | 0.69x | 600 / 1200 / 1300 | 21.09 | 1.19 | 0.00 | 1.02x | 0.005 |
| request-cache | 4 | system_malloc | 5644981.47 | 1.00x | 1000 / 1400 / 1500 | 3.77 | n/a | n/a | 1.05x | 0.018 |
| request-cache | 4 | memguard | 2277445.21 | 0.40x | 1900 / 3400 / 5100 | 21.16 | 4.75 | 3.00 | 1.10x | 0.035 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
