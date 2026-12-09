# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 52236737.94 | 1.00x | n/a | 36 / 61 / 83 | 5.01 | n/a | n/a | n/a | n/a | 1.33x | 0.090 |
| pair | 1 | memguard | 5805418.17 | 0.11x | 1.00x | 196 / 228 / 291 | 11.21 | 1.38 | 0.00 | n/a | n/a | 1.02x | 0.007 |
| pair | 1 | memguard_thread_cache | 5880517.18 | 0.11x | 1.01x | 192 / 212 / 262 | 11.25 | 1.38 | 0.00 | n/a | n/a | 1.01x | 0.004 |
| pair | 1 | mimalloc | 49313932.25 | 0.94x | n/a | 50 / 76 / 111 | 5.01 | n/a | n/a | n/a | n/a | 1.39x | 0.119 |
| pair | 1 | jemalloc | 18056297.37 | 0.35x | n/a | 54 / 75 / 95 | 5.92 | n/a | n/a | n/a | n/a | 1.58x | 0.128 |
| pair | 1 | scudo | 28064720.05 | 0.54x | n/a | 61 / 101 / 117 | 5.39 | n/a | n/a | n/a | n/a | 1.25x | 0.073 |
| pair | 4 | system_malloc | 87428731.92 | 1.00x | n/a | 53 / 89 / 119 | 5.09 | n/a | n/a | n/a | n/a | 1.91x | 0.269 |
| pair | 4 | memguard | 3779893.49 | 0.04x | 1.00x | 936 / 2463 / 5861 | 11.45 | 5.50 | 3.00 | n/a | n/a | 1.16x | 0.053 |
| pair | 4 | memguard_thread_cache | 3432939.37 | 0.04x | 0.91x | 751 / 3213 / 8321 | 11.48 | 5.44 | 3.00 | n/a | n/a | 1.27x | 0.095 |
| pair | 4 | mimalloc | 104200382.55 | 1.19x | n/a | 62 / 91 / 137 | 5.34 | n/a | n/a | n/a | n/a | 1.34x | 0.086 |
| pair | 4 | jemalloc | 31477124.67 | 0.36x | n/a | 74 / 505 / 1674 | 7.54 | n/a | n/a | n/a | n/a | 1.53x | 0.159 |
| pair | 4 | scudo | 42639447.92 | 0.49x | n/a | 95 / 122 / 188 | 5.45 | n/a | n/a | n/a | n/a | 1.21x | 0.051 |
| churn | 1 | system_malloc | 46199875.45 | 1.00x | n/a | 49 / 82 / 95 | 5.00 | n/a | n/a | n/a | n/a | 1.50x | 0.177 |
| churn | 1 | memguard | 5799001.50 | 0.13x | 1.00x | 197 / 267 / 282 | 11.48 | 1.38 | 0.00 | n/a | n/a | 1.27x | 0.076 |
| churn | 1 | memguard_thread_cache | 5875062.16 | 0.13x | 1.01x | 197 / 277 / 316 | 11.41 | 1.38 | 0.00 | n/a | n/a | 1.24x | 0.068 |
| churn | 1 | mimalloc | 40264278.62 | 0.87x | n/a | 55 / 84 / 120 | 5.00 | n/a | n/a | n/a | n/a | 1.76x | 0.171 |
| churn | 1 | jemalloc | 14347785.88 | 0.31x | n/a | 66 / 75 / 119 | 5.79 | n/a | n/a | n/a | n/a | 1.54x | 0.173 |
| churn | 1 | scudo | 18836268.93 | 0.41x | n/a | 90 / 106 / 133 | 5.38 | n/a | n/a | n/a | n/a | 1.17x | 0.046 |
| churn | 4 | system_malloc | 67780773.59 | 1.00x | n/a | 55 / 97 / 137 | 5.12 | n/a | n/a | n/a | n/a | 1.50x | 0.130 |
| churn | 4 | memguard | 3694569.85 | 0.05x | 1.00x | 716 / 1777 / 3039 | 11.63 | 5.50 | 3.00 | n/a | n/a | 1.18x | 0.050 |
| churn | 4 | memguard_thread_cache | 3614949.37 | 0.05x | 0.98x | 573 / 2046 / 6929 | 11.73 | 5.50 | 3.00 | n/a | n/a | 1.34x | 0.095 |
| churn | 4 | mimalloc | 64541451.14 | 0.95x | n/a | 65 / 98 / 143 | 5.36 | n/a | n/a | n/a | n/a | 1.63x | 0.167 |
| churn | 4 | jemalloc | 28036281.05 | 0.41x | n/a | 74 / 344 / 512 | 7.17 | n/a | n/a | n/a | n/a | 1.09x | 0.029 |
| churn | 4 | scudo | 33096833.02 | 0.49x | n/a | 93 / 118 / 170 | 5.40 | n/a | n/a | n/a | n/a | 1.41x | 0.139 |
| request-cache | 1 | system_malloc | 3387205.48 | 1.00x | n/a | 240 / 659 / 704 | 5.00 | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| request-cache | 1 | memguard | 1751860.09 | 0.52x | 1.00x | 436 / 1011 / 1067 | 11.73 | 1.25 | 0.00 | n/a | n/a | 1.00x | 0.002 |
| request-cache | 1 | memguard_thread_cache | 1736971.70 | 0.51x | 0.99x | 454 / 975 / 1115 | 11.73 | 1.25 | 0.00 | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | mimalloc | 3285658.00 | 0.97x | n/a | 278 / 706 / 818 | 5.15 | n/a | n/a | n/a | n/a | 1.22x | 0.096 |
| request-cache | 1 | jemalloc | 3274327.34 | 0.97x | n/a | 254 / 665 / 720 | 5.66 | n/a | n/a | n/a | n/a | 1.03x | 0.008 |
| request-cache | 1 | scudo | 2917315.23 | 0.86x | n/a | 322 / 763 / 893 | 5.57 | n/a | n/a | n/a | n/a | 1.30x | 0.123 |
| request-cache | 4 | system_malloc | 9878660.90 | 1.00x | n/a | 561 / 809 / 864 | 5.09 | n/a | n/a | n/a | n/a | 1.40x | 0.114 |
| request-cache | 4 | memguard | 1836545.96 | 0.19x | 1.00x | 2083 / 4283 / 8100 | 12.13 | 5.00 | 3.00 | n/a | n/a | 1.36x | 0.094 |
| request-cache | 4 | memguard_thread_cache | 1783695.68 | 0.18x | 0.97x | 2151 / 4264 / 8871 | 12.11 | 5.00 | 3.00 | n/a | n/a | 1.29x | 0.079 |
| request-cache | 4 | mimalloc | 7043528.80 | 0.71x | n/a | 576 / 837 / 932 | 5.20 | n/a | n/a | n/a | n/a | 1.16x | 0.045 |
| request-cache | 4 | jemalloc | 7344377.69 | 0.74x | n/a | 564 / 825 / 885 | 6.16 | n/a | n/a | n/a | n/a | 1.54x | 0.155 |
| request-cache | 4 | scudo | 5831893.34 | 0.59x | n/a | 645 / 920 / 1036 | 5.76 | n/a | n/a | n/a | n/a | 1.15x | 0.042 |
| route-index | 1 | system_malloc | 2606262.54 | 1.00x | n/a | 852 / 1258 / 2495 | 5.11 | n/a | n/a | n/a | n/a | 1.04x | 0.011 |
| route-index | 1 | memguard | 1595951.77 | 0.61x | 1.00x | 1072 / 2073 / 2992 | 12.72 | 1.81 | 0.00 | n/a | n/a | 1.02x | 0.005 |
| route-index | 1 | memguard_thread_cache | 1585047.05 | 0.61x | 0.99x | 1100 / 2094 / 3113 | 12.74 | 1.81 | 0.00 | n/a | n/a | 1.02x | 0.005 |
| route-index | 1 | mimalloc | 2565290.82 | 0.98x | n/a | 873 / 1283 / 2379 | 5.36 | n/a | n/a | n/a | n/a | 1.14x | 0.043 |
| route-index | 1 | jemalloc | 2544652.29 | 0.98x | n/a | 863 / 1258 / 1798 | 5.70 | n/a | n/a | n/a | n/a | 1.10x | 0.029 |
| route-index | 1 | scudo | 2378296.05 | 0.91x | n/a | 897 / 1321 / 2325 | 5.74 | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 4 | system_malloc | 6778242.18 | 1.00x | n/a | 312 / 1251 / 1540 | 5.83 | n/a | n/a | n/a | n/a | 1.61x | 0.166 |
| route-index | 4 | memguard | 2165727.77 | 0.32x | 1.00x | 688 / 3162 / 5661 | 14.07 | 6.38 | 3.00 | n/a | n/a | 1.38x | 0.113 |
| route-index | 4 | memguard_thread_cache | 2088479.48 | 0.31x | 0.96x | 691 / 3261 / 5973 | 14.01 | 6.38 | 3.00 | n/a | n/a | 1.13x | 0.035 |
| route-index | 4 | mimalloc | 6016096.07 | 0.89x | n/a | 314 / 1261 / 1529 | 6.36 | n/a | n/a | n/a | n/a | 1.15x | 0.048 |
| route-index | 4 | jemalloc | 5613795.57 | 0.83x | n/a | 317 / 1249 / 1518 | 7.00 | n/a | n/a | n/a | n/a | 1.66x | 0.182 |
| route-index | 4 | scudo | 5095728.68 | 0.75x | n/a | 343 / 1330 / 1768 | 6.92 | n/a | n/a | n/a | n/a | 1.45x | 0.122 |
| fragmentation | 1 | system_malloc | 16757927.55 | 1.00x | n/a | 70 / 90 / 108 | 6.21 | n/a | n/a | n/a | n/a | 1.65x | 0.173 |
| fragmentation | 1 | memguard | 5393378.17 | 0.32x | 1.00x | 141 / 174 / 237 | 13.83 | 5.00 | 4.00 | 2.49 | 0.03 | 1.09x | 0.032 |
| fragmentation | 1 | memguard_thread_cache | 5622823.26 | 0.34x | 1.04x | 140 / 169 / 198 | 13.85 | 5.00 | 4.00 | 2.49 | 0.03 | 1.07x | 0.026 |
| fragmentation | 1 | mimalloc | 12258394.70 | 0.73x | n/a | 52 / 73 / 84 | 8.23 | n/a | n/a | n/a | n/a | 1.16x | 0.048 |
| fragmentation | 1 | jemalloc | 9738672.46 | 0.58x | n/a | 52 / 78 / 299 | 8.50 | n/a | n/a | n/a | n/a | 1.12x | 0.035 |
| fragmentation | 1 | scudo | 6814806.94 | 0.41x | n/a | 71 / 92 / 104 | 7.99 | n/a | n/a | n/a | n/a | 1.39x | 0.110 |
| sqlite | 1 | system_malloc | 298269.03 | 1.00x | n/a | 3628 / 4324 / 5997 | 5.75 | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| sqlite | 1 | memguard | 210599.22 | 0.71x | 1.00x | 4988 / 5705 / 8472 | 13.16 | 1.69 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_thread_cache | 204483.97 | 0.69x | 0.97x | 5127 / 5863 / 8239 | 13.16 | 1.69 | 0.00 | n/a | n/a | 1.02x | 0.007 |
| sqlite | 1 | mimalloc | 300182.71 | 1.01x | n/a | 3558 / 5510 / 8185 | 8.52 | n/a | n/a | n/a | n/a | 1.32x | 0.101 |
| sqlite | 1 | jemalloc | 314086.82 | 1.05x | n/a | 3452 / 4160 / 5303 | 6.70 | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | scudo | 246561.73 | 0.83x | n/a | 4071 / 6220 / 14058 | 8.79 | n/a | n/a | n/a | n/a | 1.12x | 0.035 |

For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache; other allocators report `null`. The `vs uncached memguard` column compares the cached backend with the uncached backend under the same profile and workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
