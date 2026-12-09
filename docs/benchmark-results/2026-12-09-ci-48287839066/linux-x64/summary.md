# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 35510613.32 | 1.00x | 41 / 89 / 112 | 4.67 | n/a | n/a | 1.34x | 0.115 |
| pair | 1 | memguard | 4019837.01 | 0.11x | 269 / 296 / 387 | 11.00 | 1.38 | 0.00 | 1.06x | 0.019 |
| pair | 1 | mimalloc | 33792443.10 | 0.95x | 57 / 92 / 145 | 4.67 | n/a | n/a | 1.38x | 0.116 |
| pair | 1 | jemalloc | 13158840.10 | 0.37x | 54 / 83 / 113 | 5.73 | n/a | n/a | 1.16x | 0.047 |
| pair | 1 | scudo | 18508844.22 | 0.52x | 79 / 136 / 171 | 5.13 | n/a | n/a | 1.55x | 0.168 |
| pair | 4 | system_malloc | 65189823.80 | 1.00x | 66 / 117 / 160 | 4.60 | n/a | n/a | 1.53x | 0.199 |
| pair | 4 | memguard | 3315740.03 | 0.05x | 1070 / 2650 / 5129 | 11.16 | 5.50 | 3.00 | 1.08x | 0.025 |
| pair | 4 | mimalloc | 75212138.19 | 1.15x | 67 / 109 / 168 | 5.15 | n/a | n/a | 1.34x | 0.093 |
| pair | 4 | jemalloc | 19945966.38 | 0.31x | 83 / 824 / 2585 | 7.35 | n/a | n/a | 1.52x | 0.155 |
| pair | 4 | scudo | 31960140.59 | 0.49x | 108 / 158 / 206 | 5.24 | n/a | n/a | 1.19x | 0.057 |
| churn | 1 | system_malloc | 27182015.94 | 1.00x | 57 / 106 / 124 | 4.67 | n/a | n/a | 1.52x | 0.168 |
| churn | 1 | memguard | 4015823.55 | 0.15x | 275 / 373 / 409 | 11.27 | 1.38 | 0.00 | 1.15x | 0.048 |
| churn | 1 | mimalloc | 29040819.49 | 1.07x | 64 / 102 / 134 | 4.67 | n/a | n/a | 1.33x | 0.097 |
| churn | 1 | jemalloc | 9128332.77 | 0.34x | 75 / 96 / 122 | 5.60 | n/a | n/a | 1.98x | 0.271 |
| churn | 1 | scudo | 13260061.77 | 0.49x | 111 / 128 / 156 | 5.15 | n/a | n/a | 1.10x | 0.032 |
| churn | 4 | system_malloc | 46686752.09 | 1.00x | 69 / 126 / 173 | 4.67 | n/a | n/a | 1.98x | 0.303 |
| churn | 4 | memguard | 3303142.54 | 0.07x | 809 / 1872 / 2767 | 11.27 | 5.50 | 3.00 | 1.19x | 0.061 |
| churn | 4 | mimalloc | 51278241.57 | 1.10x | 75 / 125 / 174 | 5.16 | n/a | n/a | 1.53x | 0.143 |
| churn | 4 | jemalloc | 19590209.55 | 0.42x | 83 / 544 / 746 | 6.98 | n/a | n/a | 1.37x | 0.117 |
| churn | 4 | scudo | 25267317.96 | 0.54x | 109 / 159 / 199 | 5.26 | n/a | n/a | 1.41x | 0.117 |
| request-cache | 1 | system_malloc | 2608366.82 | 1.00x | 302 / 835 / 907 | 4.70 | n/a | n/a | 1.15x | 0.046 |
| request-cache | 1 | memguard | 1304840.45 | 0.50x | 584 / 1325 / 1414 | 11.53 | 1.25 | 0.00 | 1.04x | 0.016 |
| request-cache | 1 | mimalloc | 2367057.19 | 0.91x | 356 / 903 / 1080 | 4.70 | n/a | n/a | 1.33x | 0.090 |
| request-cache | 1 | jemalloc | 2507552.50 | 0.96x | 321 / 851 / 947 | 5.48 | n/a | n/a | 1.07x | 0.024 |
| request-cache | 1 | scudo | 2182240.76 | 0.84x | 396 / 965 / 1204 | 5.23 | n/a | n/a | 1.35x | 0.105 |
| request-cache | 4 | system_malloc | 7682108.81 | 1.00x | 735 / 1061 / 1139 | 4.72 | n/a | n/a | 1.33x | 0.098 |
| request-cache | 4 | memguard | 1688301.63 | 0.22x | 2388 / 4437 / 10806 | 11.86 | 5.00 | 3.00 | 1.25x | 0.075 |
| request-cache | 4 | mimalloc | 5251590.44 | 0.68x | 738 / 1097 / 1246 | 4.77 | n/a | n/a | 1.21x | 0.059 |
| request-cache | 4 | jemalloc | 5700717.03 | 0.74x | 755 / 1089 / 1185 | 5.84 | n/a | n/a | 1.46x | 0.131 |
| request-cache | 4 | scudo | 4387829.55 | 0.57x | 859 / 1234 / 1492 | 5.33 | n/a | n/a | 1.18x | 0.057 |
| route-index | 1 | system_malloc | 1943196.67 | 1.00x | 1112 / 1646 / 3973 | 4.70 | n/a | n/a | 1.07x | 0.024 |
| route-index | 1 | memguard | 1141785.23 | 0.59x | 1407 / 2706 / 4123 | 12.51 | 1.81 | 0.00 | 1.04x | 0.012 |
| route-index | 1 | mimalloc | 1808854.38 | 0.93x | 1171 / 1788 / 5504 | 4.99 | n/a | n/a | 1.18x | 0.059 |
| route-index | 1 | jemalloc | 1909640.76 | 0.98x | 1110 / 1619 / 2724 | 5.60 | n/a | n/a | 1.09x | 0.027 |
| route-index | 1 | scudo | 1660461.25 | 0.85x | 1195 / 1815 / 3367 | 5.60 | n/a | n/a | 1.16x | 0.050 |
| route-index | 4 | system_malloc | 5448923.53 | 1.00x | 384 / 1647 / 2078 | 5.55 | n/a | n/a | 1.86x | 0.215 |
| route-index | 4 | memguard | 1880954.53 | 0.35x | 818 / 3463 / 6583 | 13.75 | 6.38 | 3.00 | 1.30x | 0.078 |
| route-index | 4 | mimalloc | 4541820.32 | 0.83x | 391 / 1664 / 2128 | 6.14 | n/a | n/a | 1.31x | 0.085 |
| route-index | 4 | jemalloc | 4308555.94 | 0.79x | 392 / 1676 / 2150 | 6.73 | n/a | n/a | 1.57x | 0.168 |
| route-index | 4 | scudo | 3769855.77 | 0.69x | 432 / 1765 / 2296 | 6.70 | n/a | n/a | 1.17x | 0.047 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
