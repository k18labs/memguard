# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 41907793.63 | 1.00x | 39 / 78 / 90 | 4.69 | n/a | n/a | 1.37x | 0.138 |
| pair | 1 | memguard | 5655016.30 | 0.13x | 196 / 218 / 292 | 11.05 | 1.38 | 0.00 | 1.03x | 0.009 |
| pair | 1 | mimalloc | 47508454.72 | 1.13x | 50 / 82 / 150 | 4.69 | n/a | n/a | 1.51x | 0.152 |
| pair | 1 | jemalloc | 18331627.58 | 0.44x | 52 / 71 / 86 | 5.73 | n/a | n/a | 1.09x | 0.029 |
| pair | 1 | scudo | 28878055.77 | 0.69x | 61 / 96 / 107 | 5.20 | n/a | n/a | 1.16x | 0.052 |
| pair | 4 | system_malloc | 86225089.30 | 1.00x | 53 / 91 / 135 | 4.64 | n/a | n/a | 1.77x | 0.248 |
| pair | 4 | memguard | 3334590.29 | 0.04x | 1045 / 2672 / 6041 | 11.18 | 5.50 | 3.00 | 1.10x | 0.030 |
| pair | 4 | mimalloc | 103295354.21 | 1.20x | 59 / 90 / 157 | 5.03 | n/a | n/a | 1.30x | 0.099 |
| pair | 4 | jemalloc | 31423582.15 | 0.36x | 74 / 507 / 1651 | 7.36 | n/a | n/a | 1.51x | 0.156 |
| pair | 4 | scudo | 43979473.90 | 0.51x | 90 / 139 / 223 | 5.23 | n/a | n/a | 1.18x | 0.065 |
| churn | 1 | system_malloc | 47592950.82 | 1.00x | 49 / 83 / 113 | 4.67 | n/a | n/a | 1.52x | 0.185 |
| churn | 1 | memguard | 5567845.80 | 0.12x | 205 / 275 / 300 | 11.26 | 1.38 | 0.00 | 1.18x | 0.053 |
| churn | 1 | mimalloc | 42253568.74 | 0.89x | 53 / 75 / 101 | 4.67 | n/a | n/a | 1.43x | 0.114 |
| churn | 1 | jemalloc | 14154065.30 | 0.30x | 67 / 83 / 122 | 5.60 | n/a | n/a | 1.55x | 0.175 |
| churn | 1 | scudo | 18463345.60 | 0.39x | 88 / 104 / 153 | 5.21 | n/a | n/a | 1.30x | 0.090 |
| churn | 4 | system_malloc | 84662508.26 | 1.00x | 56 / 108 / 160 | 4.69 | n/a | n/a | 2.09x | 0.244 |
| churn | 4 | memguard | 3480930.85 | 0.04x | 795 / 1869 / 3506 | 11.33 | 5.50 | 3.00 | 1.15x | 0.051 |
| churn | 4 | mimalloc | 62828938.95 | 0.74x | 66 / 103 / 168 | 5.27 | n/a | n/a | 1.43x | 0.098 |
| churn | 4 | jemalloc | 27550031.80 | 0.33x | 75 / 350 / 498 | 6.98 | n/a | n/a | 1.68x | 0.165 |
| churn | 4 | scudo | 34596515.54 | 0.41x | 94 / 122 / 184 | 5.16 | n/a | n/a | 1.54x | 0.132 |
| request-cache | 1 | system_malloc | 3291428.40 | 1.00x | 245 / 668 / 725 | 4.70 | n/a | n/a | 1.03x | 0.012 |
| request-cache | 1 | memguard | 1744896.00 | 0.53x | 442 / 1028 / 1093 | 11.55 | 1.25 | 0.00 | 1.02x | 0.006 |
| request-cache | 1 | mimalloc | 3262109.52 | 0.99x | 263 / 686 / 790 | 4.70 | n/a | n/a | 1.23x | 0.064 |
| request-cache | 1 | jemalloc | 3221818.46 | 0.98x | 253 / 673 / 737 | 5.48 | n/a | n/a | 1.04x | 0.012 |
| request-cache | 1 | scudo | 2822959.08 | 0.86x | 301 / 724 / 865 | 5.22 | n/a | n/a | 1.30x | 0.079 |
| request-cache | 4 | system_malloc | 9313379.05 | 1.00x | 569 / 819 / 880 | 4.66 | n/a | n/a | 1.53x | 0.147 |
| request-cache | 4 | memguard | 1671488.17 | 0.18x | 2312 / 4595 / 8482 | 11.88 | 5.00 | 3.00 | 1.11x | 0.039 |
| request-cache | 4 | mimalloc | 6762422.34 | 0.73x | 571 / 839 / 924 | 4.79 | n/a | n/a | 1.14x | 0.041 |
| request-cache | 4 | jemalloc | 7246022.39 | 0.78x | 568 / 831 / 899 | 5.73 | n/a | n/a | 1.43x | 0.136 |
| request-cache | 4 | scudo | 6052881.12 | 0.65x | 648 / 930 / 1087 | 5.34 | n/a | n/a | 1.13x | 0.045 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
