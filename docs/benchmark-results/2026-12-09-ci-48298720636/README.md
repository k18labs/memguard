# Native Linux allocator benchmark study

The [hosted CI run](https://github.com/k18labs/memguard/actions/runs/48298720636) passed on the PR merge revision `6fd7e676013219cf4106f2647684faaa05a56c08`, which includes PR head `b5be0817a713a858fcbb8c972acfcb049c3fb0b7`. It compared system malloc, memguard, mimalloc, jemalloc, and loaded Scudo across the existing Linux scenarios and a new SQLite workload. Raw JSON, summary data, and host metadata are committed beside this report.

For SQLite, memguard measured 207,416 requests/s (0.71x system malloc's 294,053 requests/s), with p99 sampled latency of 8.44 µs versus 6.00 µs, and peak RSS of 13.16 MiB versus 5.69 MiB. These are informational measurements from one hosted runner; they do not establish general application performance or DESIGN.md targets.

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 49244115.14 | 1.00x | 39 / 74 / 116 | 5.09 | n/a | n/a | n/a | n/a | 1.34x | 0.089 |
| pair | 1 | memguard | 5687342.17 | 0.12x | 200 / 265 / 311 | 11.27 | 1.38 | 0.00 | n/a | n/a | 1.09x | 0.026 |
| pair | 1 | mimalloc | 49942790.53 | 1.01x | 50 / 77 / 140 | 5.09 | n/a | n/a | n/a | n/a | 1.44x | 0.119 |
| pair | 1 | jemalloc | 17731483.63 | 0.36x | 52 / 73 / 96 | 5.92 | n/a | n/a | n/a | n/a | 1.12x | 0.035 |
| pair | 1 | scudo | 27166305.74 | 0.55x | 65 / 105 / 146 | 5.38 | n/a | n/a | n/a | n/a | 1.75x | 0.177 |
| pair | 4 | system_malloc | 113259069.36 | 1.00x | 56 / 91 / 133 | 4.98 | n/a | n/a | n/a | n/a | 1.67x | 0.176 |
| pair | 4 | memguard | 3402963.22 | 0.03x | 1061 / 2673 / 6486 | 11.47 | 5.50 | 3.00 | n/a | n/a | 1.16x | 0.063 |
| pair | 4 | mimalloc | 102674754.36 | 0.91x | 61 / 98 / 192 | 5.30 | n/a | n/a | n/a | n/a | 1.18x | 0.056 |
| pair | 4 | jemalloc | 33164444.78 | 0.29x | 73 / 511 / 1376 | 7.54 | n/a | n/a | n/a | n/a | 1.50x | 0.144 |
| pair | 4 | scudo | 44236134.03 | 0.39x | 92 / 129 / 226 | 5.32 | n/a | n/a | n/a | n/a | 1.15x | 0.044 |
| churn | 1 | system_malloc | 33553291.94 | 1.00x | 51 / 86 / 95 | 5.05 | n/a | n/a | n/a | n/a | 1.49x | 0.189 |
| churn | 1 | memguard | 5699826.39 | 0.17x | 201 / 267 / 288 | 11.47 | 1.38 | 0.00 | n/a | n/a | 1.16x | 0.048 |
| churn | 1 | mimalloc | 36241725.79 | 1.08x | 55 / 89 / 155 | 5.05 | n/a | n/a | n/a | n/a | 1.34x | 0.094 |
| churn | 1 | jemalloc | 14183986.73 | 0.42x | 67 / 76 / 95 | 5.79 | n/a | n/a | n/a | n/a | 1.66x | 0.195 |
| churn | 1 | scudo | 18708256.62 | 0.56x | 83 / 102 / 124 | 5.29 | n/a | n/a | n/a | n/a | 1.39x | 0.134 |
| churn | 4 | system_malloc | 89869363.65 | 1.00x | 56 / 106 / 158 | 5.02 | n/a | n/a | n/a | n/a | 1.93x | 0.277 |
| churn | 4 | memguard | 3392659.11 | 0.04x | 805 / 1910 / 3224 | 11.60 | 5.50 | 3.00 | n/a | n/a | 1.06x | 0.019 |
| churn | 4 | mimalloc | 67495215.43 | 0.75x | 65 / 116 / 182 | 5.22 | n/a | n/a | n/a | n/a | 1.58x | 0.156 |
| churn | 4 | jemalloc | 27269659.75 | 0.30x | 75 / 352 / 551 | 7.07 | n/a | n/a | n/a | n/a | 1.26x | 0.073 |
| churn | 4 | scudo | 33126077.27 | 0.37x | 89 / 137 / 216 | 5.45 | n/a | n/a | n/a | n/a | 1.52x | 0.120 |
| request-cache | 1 | system_malloc | 3280115.21 | 1.00x | 249 / 667 / 720 | 4.99 | n/a | n/a | n/a | n/a | 1.04x | 0.015 |
| request-cache | 1 | memguard | 1719635.57 | 0.52x | 444 / 1024 / 1087 | 11.71 | 1.25 | 0.00 | n/a | n/a | 1.01x | 0.005 |
| request-cache | 1 | mimalloc | 3208759.86 | 0.98x | 278 / 704 / 810 | 5.19 | n/a | n/a | n/a | n/a | 1.24x | 0.086 |
| request-cache | 1 | jemalloc | 3230452.26 | 0.98x | 254 / 672 / 725 | 5.67 | n/a | n/a | n/a | n/a | 1.04x | 0.012 |
| request-cache | 1 | scudo | 2839967.38 | 0.87x | 301 / 728 / 868 | 5.37 | n/a | n/a | n/a | n/a | 1.31x | 0.079 |
| request-cache | 4 | system_malloc | 9517223.61 | 1.00x | 566 / 815 / 881 | 5.01 | n/a | n/a | n/a | n/a | 1.38x | 0.118 |
| request-cache | 4 | memguard | 1752350.47 | 0.18x | 2265 / 4312 / 8440 | 11.93 | 5.00 | 3.00 | n/a | n/a | 1.19x | 0.061 |
| request-cache | 4 | mimalloc | 7024558.81 | 0.74x | 575 / 842 / 966 | 5.13 | n/a | n/a | n/a | n/a | 1.14x | 0.047 |
| request-cache | 4 | jemalloc | 7063638.94 | 0.74x | 577 / 831 / 889 | 6.05 | n/a | n/a | n/a | n/a | 1.58x | 0.165 |
| request-cache | 4 | scudo | 5845921.50 | 0.61x | 645 / 930 / 1118 | 5.48 | n/a | n/a | n/a | n/a | 1.24x | 0.064 |
| route-index | 1 | system_malloc | 2532887.97 | 1.00x | 866 / 1273 / 2777 | 5.09 | n/a | n/a | n/a | n/a | 1.05x | 0.018 |
| route-index | 1 | memguard | 1560369.49 | 0.62x | 1080 / 2106 / 3232 | 12.73 | 1.81 | 0.00 | n/a | n/a | 1.06x | 0.019 |
| route-index | 1 | mimalloc | 2248908.27 | 0.89x | 922 / 1381 / 2818 | 5.29 | n/a | n/a | n/a | n/a | 1.21x | 0.068 |
| route-index | 1 | jemalloc | 2536632.14 | 1.00x | 869 / 1265 / 2067 | 5.79 | n/a | n/a | n/a | n/a | 1.06x | 0.018 |
| route-index | 1 | scudo | 1997793.64 | 0.79x | 957 / 1475 / 2740 | 5.79 | n/a | n/a | n/a | n/a | 1.23x | 0.087 |
| route-index | 4 | system_malloc | 5679713.70 | 1.00x | 314 / 1265 / 1558 | 5.78 | n/a | n/a | n/a | n/a | 1.66x | 0.213 |
| route-index | 4 | memguard | 2066947.18 | 0.36x | 740 / 3202 / 5924 | 13.86 | 6.38 | 3.00 | n/a | n/a | 1.16x | 0.047 |
| route-index | 4 | mimalloc | 5711122.98 | 1.01x | 315 / 1270 / 1572 | 6.31 | n/a | n/a | n/a | n/a | 1.18x | 0.045 |
| route-index | 4 | jemalloc | 5673602.34 | 1.00x | 318 / 1261 / 1547 | 6.94 | n/a | n/a | n/a | n/a | 1.79x | 0.188 |
| route-index | 4 | scudo | 4925799.00 | 0.87x | 346 / 1355 / 1772 | 6.80 | n/a | n/a | n/a | n/a | 1.13x | 0.044 |
| fragmentation | 1 | system_malloc | 15476510.14 | 1.00x | 64 / 88 / 97 | 6.18 | n/a | n/a | n/a | n/a | 1.29x | 0.084 |
| fragmentation | 1 | memguard | 4982882.55 | 0.32x | 145 / 232 / 265 | 13.81 | 5.00 | 4.00 | 2.49 | 0.03 | 1.34x | 0.087 |
| fragmentation | 1 | mimalloc | 10528083.40 | 0.68x | 53 / 72 / 80 | 8.20 | n/a | n/a | n/a | n/a | 1.30x | 0.081 |
| fragmentation | 1 | jemalloc | 8615672.51 | 0.56x | 51 / 77 / 308 | 8.54 | n/a | n/a | n/a | n/a | 1.19x | 0.056 |
| fragmentation | 1 | scudo | 6980317.95 | 0.45x | 55 / 72 / 85 | 8.03 | n/a | n/a | n/a | n/a | 1.20x | 0.062 |
| sqlite | 1 | system_malloc | 294053.29 | 1.00x | 3671 / 4387 / 5998 | 5.69 | n/a | n/a | n/a | n/a | 1.02x | 0.008 |
| sqlite | 1 | memguard | 207416.26 | 0.71x | 5012 / 5775 / 8443 | 13.16 | 1.69 | 0.00 | n/a | n/a | 1.02x | 0.005 |
| sqlite | 1 | mimalloc | 242586.38 | 0.82x | 4414 / 6156 / 9514 | 7.83 | n/a | n/a | n/a | n/a | 1.38x | 0.125 |
| sqlite | 1 | jemalloc | 307679.29 | 1.05x | 3502 / 4219 / 5399 | 6.66 | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | scudo | 232896.65 | 0.79x | 4217 / 6453 / 15403 | 8.74 | n/a | n/a | n/a | n/a | 1.19x | 0.059 |

For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard; other allocators report `null`. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
