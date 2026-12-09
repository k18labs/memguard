# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 45509736.35 | 1.00x | n/a | 40 / 77 / 89 | 5.23 | n/a | n/a | n/a | n/a | 1.43x | 0.135 |
| pair | 1 | memguard | performance | 5749007.09 | 0.13x | n/a | 197 / 223 / 284 | 11.23 | 1.38 | 0.00 | n/a | n/a | 1.01x | 0.004 |
| pair | 1 | memguard_thread_cache | performance | 5807651.17 | 0.13x | 1.01x | 196 / 217 / 278 | 11.25 | 1.38 | 0.00 | n/a | n/a | 1.01x | 0.003 |
| pair | 1 | memguard_balanced | balanced | 619970.70 | 0.01x | n/a | 681 / 6861 / 8637 | 20.11 | 29.44 | 0.04 | n/a | n/a | 1.02x | 0.008 |
| pair | 1 | mimalloc | n/a | 49599607.17 | 1.09x | n/a | 49 / 76 / 129 | 5.23 | n/a | n/a | n/a | n/a | 1.32x | 0.082 |
| pair | 1 | jemalloc | n/a | 17970218.85 | 0.39x | n/a | 53 / 73 / 100 | 5.81 | n/a | n/a | n/a | n/a | 1.10x | 0.033 |
| pair | 1 | scudo | n/a | 26854984.56 | 0.59x | n/a | 67 / 109 / 146 | 5.28 | n/a | n/a | n/a | n/a | 1.56x | 0.174 |
| pair | 4 | system_malloc | n/a | 99261445.22 | 1.00x | n/a | 59 / 93 / 125 | 4.99 | n/a | n/a | n/a | n/a | 1.75x | 0.206 |
| pair | 4 | memguard | performance | 3961116.86 | 0.04x | n/a | 871 / 2396 / 6817 | 11.49 | 5.50 | 3.00 | n/a | n/a | 1.11x | 0.035 |
| pair | 4 | memguard_thread_cache | performance | 3449221.53 | 0.03x | 0.87x | 734 / 4384 / 9332 | 11.43 | 5.44 | 3.00 | n/a | n/a | 1.54x | 0.120 |
| pair | 4 | memguard_balanced | balanced | 209777.34 | 0.00x | n/a | 3535 / 140948 / 260158 | 24.29 | 29.62 | 0.26 | n/a | n/a | 1.02x | 0.009 |
| pair | 4 | mimalloc | n/a | 100470919.76 | 1.01x | n/a | 62 / 92 / 166 | 5.31 | n/a | n/a | n/a | n/a | 1.31x | 0.103 |
| pair | 4 | jemalloc | n/a | 31183699.31 | 0.31x | n/a | 74 / 498 / 1682 | 7.55 | n/a | n/a | n/a | n/a | 1.50x | 0.155 |
| pair | 4 | scudo | n/a | 43204613.65 | 0.44x | n/a | 93 / 126 / 209 | 5.40 | n/a | n/a | n/a | n/a | 1.13x | 0.037 |
| churn | 1 | system_malloc | n/a | 33672029.05 | 1.00x | n/a | 51 / 84 / 92 | 5.23 | n/a | n/a | n/a | n/a | 1.53x | 0.163 |
| churn | 1 | memguard | performance | 5709621.77 | 0.17x | n/a | 200 / 235 / 280 | 11.48 | 1.38 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| churn | 1 | memguard_thread_cache | performance | 5751122.97 | 0.17x | 1.01x | 199 / 231 / 279 | 11.39 | 1.38 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| churn | 1 | memguard_balanced | balanced | 488765.45 | 0.01x | n/a | 684 / 9940 / 12157 | 20.14 | 29.44 | 0.04 | n/a | n/a | 1.01x | 0.004 |
| churn | 1 | mimalloc | n/a | 37871586.54 | 1.12x | n/a | 55 / 102 / 177 | 5.23 | n/a | n/a | n/a | n/a | 1.16x | 0.048 |
| churn | 1 | jemalloc | n/a | 14263926.14 | 0.42x | n/a | 65 / 78 / 129 | 5.80 | n/a | n/a | n/a | n/a | 1.58x | 0.178 |
| churn | 1 | scudo | n/a | 18614784.53 | 0.55x | n/a | 87 / 102 / 137 | 5.30 | n/a | n/a | n/a | n/a | 1.17x | 0.055 |
| churn | 4 | system_malloc | n/a | 66050710.76 | 1.00x | n/a | 57 / 101 / 162 | 5.01 | n/a | n/a | n/a | n/a | 1.91x | 0.324 |
| churn | 4 | memguard | performance | 3640517.50 | 0.06x | n/a | 735 / 1741 / 3523 | 11.53 | 5.50 | 3.00 | n/a | n/a | 1.15x | 0.049 |
| churn | 4 | memguard_thread_cache | performance | 3575106.54 | 0.05x | 0.98x | 556 / 2284 / 6882 | 11.61 | 5.50 | 3.00 | n/a | n/a | 1.40x | 0.116 |
| churn | 4 | memguard_balanced | balanced | 240741.29 | 0.00x | n/a | 2948 / 95575 / 217823 | 24.94 | 29.61 | 0.49 | n/a | n/a | 1.03x | 0.010 |
| churn | 4 | mimalloc | n/a | 60279669.03 | 0.91x | n/a | 64 / 99 / 158 | 5.34 | n/a | n/a | n/a | n/a | 1.53x | 0.145 |
| churn | 4 | jemalloc | n/a | 27864879.72 | 0.42x | n/a | 74 / 349 / 512 | 7.21 | n/a | n/a | n/a | n/a | 1.18x | 0.048 |
| churn | 4 | scudo | n/a | 33777414.86 | 0.51x | n/a | 88 / 126 / 230 | 5.41 | n/a | n/a | n/a | n/a | 1.50x | 0.113 |
| request-cache | 1 | system_malloc | n/a | 3346463.52 | 1.00x | n/a | 248 / 665 / 721 | 5.01 | n/a | n/a | n/a | n/a | 1.06x | 0.023 |
| request-cache | 1 | memguard | performance | 1729010.58 | 0.52x | n/a | 438 / 1023 / 1087 | 11.75 | 1.25 | 0.00 | n/a | n/a | 1.02x | 0.005 |
| request-cache | 1 | memguard_thread_cache | performance | 1723543.31 | 0.52x | 1.00x | 454 / 983 / 1118 | 11.73 | 1.25 | 0.00 | n/a | n/a | 1.02x | 0.007 |
| request-cache | 1 | memguard_balanced | balanced | 139918.41 | 0.04x | n/a | 5800 / 16897 / 21740 | 14.07 | 3.74 | 0.00 | n/a | n/a | 1.01x | 0.003 |
| request-cache | 1 | mimalloc | n/a | 3218846.68 | 0.96x | n/a | 265 / 684 / 788 | 5.15 | n/a | n/a | n/a | n/a | 1.20x | 0.057 |
| request-cache | 1 | jemalloc | n/a | 3286550.60 | 0.98x | n/a | 250 / 672 / 726 | 5.67 | n/a | n/a | n/a | n/a | 1.03x | 0.011 |
| request-cache | 1 | scudo | n/a | 2881693.40 | 0.86x | n/a | 293 / 714 / 823 | 5.36 | n/a | n/a | n/a | n/a | 1.16x | 0.046 |
| request-cache | 4 | system_malloc | n/a | 8287498.97 | 1.00x | n/a | 556 / 809 / 872 | 5.14 | n/a | n/a | n/a | n/a | 1.55x | 0.150 |
| request-cache | 4 | memguard | performance | 1916597.02 | 0.23x | n/a | 2092 / 4071 / 8789 | 12.00 | 5.00 | 3.00 | n/a | n/a | 1.34x | 0.079 |
| request-cache | 4 | memguard_thread_cache | performance | 1713092.50 | 0.21x | 0.89x | 2192 / 4589 / 10353 | 12.00 | 5.00 | 3.00 | n/a | n/a | 1.25x | 0.079 |
| request-cache | 4 | memguard_balanced | balanced | 82088.63 | 0.01x | n/a | 19810 / 313487 / 578119 | 14.37 | 4.76 | 0.00 | n/a | n/a | 1.03x | 0.008 |
| request-cache | 4 | mimalloc | n/a | 6870048.73 | 0.83x | n/a | 574 / 836 / 929 | 5.14 | n/a | n/a | n/a | n/a | 1.15x | 0.046 |
| request-cache | 4 | jemalloc | n/a | 7669336.26 | 0.93x | n/a | 576 / 829 / 894 | 6.05 | n/a | n/a | n/a | n/a | 1.52x | 0.127 |
| request-cache | 4 | scudo | n/a | 5713471.95 | 0.69x | n/a | 645 / 925 / 1074 | 5.55 | n/a | n/a | n/a | n/a | 1.11x | 0.034 |
| route-index | 1 | system_malloc | n/a | 2549997.48 | 1.00x | n/a | 864 / 1269 / 2962 | 5.11 | n/a | n/a | n/a | n/a | 1.11x | 0.034 |
| route-index | 1 | memguard | performance | 1560107.19 | 0.61x | n/a | 1070 / 2082 / 3134 | 12.74 | 1.81 | 0.00 | n/a | n/a | 1.03x | 0.009 |
| route-index | 1 | memguard_thread_cache | performance | 1548728.78 | 0.61x | 0.99x | 1101 / 2095 / 3372 | 12.75 | 1.81 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| route-index | 1 | memguard_balanced | balanced | 157940.14 | 0.06x | n/a | 8273 / 13483 / 18118 | 14.80 | 4.33 | 0.00 | n/a | n/a | 1.02x | 0.007 |
| route-index | 1 | mimalloc | n/a | 2504176.97 | 0.98x | n/a | 872 / 1268 / 2672 | 5.31 | n/a | n/a | n/a | n/a | 1.13x | 0.036 |
| route-index | 1 | jemalloc | n/a | 2479420.19 | 0.97x | n/a | 864 / 1260 / 2019 | 5.80 | n/a | n/a | n/a | n/a | 1.15x | 0.043 |
| route-index | 1 | scudo | n/a | 2328732.50 | 0.91x | n/a | 901 / 1329 / 2693 | 5.77 | n/a | n/a | n/a | n/a | 1.10x | 0.033 |
| route-index | 4 | system_malloc | n/a | 6826387.64 | 1.00x | n/a | 315 / 1268 / 1557 | 5.75 | n/a | n/a | n/a | n/a | 2.05x | 0.255 |
| route-index | 4 | memguard | performance | 2172866.47 | 0.32x | n/a | 683 / 3332 / 7157 | 13.88 | 6.38 | 3.00 | n/a | n/a | 1.75x | 0.157 |
| route-index | 4 | memguard_thread_cache | performance | 1971570.16 | 0.29x | 0.91x | 699 / 3390 / 6126 | 13.99 | 6.38 | 3.00 | n/a | n/a | 1.13x | 0.043 |
| route-index | 4 | memguard_balanced | balanced | 55026.82 | 0.01x | n/a | 14639 / 342236 / 1158931 | 27.24 | 9.19 | 0.00 | n/a | n/a | 1.02x | 0.007 |
| route-index | 4 | mimalloc | n/a | 5418130.32 | 0.79x | n/a | 315 / 1280 / 1568 | 6.22 | n/a | n/a | n/a | n/a | 1.22x | 0.058 |
| route-index | 4 | jemalloc | n/a | 5500125.37 | 0.81x | n/a | 318 / 1257 / 1542 | 6.96 | n/a | n/a | n/a | n/a | 1.81x | 0.199 |
| route-index | 4 | scudo | n/a | 4841231.22 | 0.71x | n/a | 345 / 1352 / 1849 | 6.88 | n/a | n/a | n/a | n/a | 1.10x | 0.034 |
| fragmentation | 1 | system_malloc | n/a | 14779377.15 | 1.00x | n/a | 63 / 85 / 89 | 6.25 | n/a | n/a | n/a | n/a | 1.14x | 0.038 |
| fragmentation | 1 | memguard | performance | 4864104.22 | 0.33x | n/a | 145 / 238 / 353 | 13.81 | 5.00 | 4.00 | 2.49 | 0.03 | 1.23x | 0.063 |
| fragmentation | 1 | memguard_thread_cache | performance | 5196207.50 | 0.35x | 1.07x | 144 / 171 / 205 | 13.80 | 5.00 | 4.00 | 2.49 | 0.03 | 1.10x | 0.029 |
| fragmentation | 1 | memguard_balanced | balanced | 150123.70 | 0.01x | n/a | 7055 / 10876 / 16945 | 45.27 | 49.99 | 0.34 | 0.23 | 0.00 | 1.05x | 0.017 |
| fragmentation | 1 | mimalloc | n/a | 10264685.17 | 0.69x | n/a | 57 / 74 / 96 | 8.20 | n/a | n/a | n/a | n/a | 1.37x | 0.098 |
| fragmentation | 1 | jemalloc | n/a | 8179219.79 | 0.55x | n/a | 52 / 80 / 310 | 8.55 | n/a | n/a | n/a | n/a | 1.11x | 0.035 |
| fragmentation | 1 | scudo | n/a | 6281067.73 | 0.42x | n/a | 61 / 89 / 106 | 7.92 | n/a | n/a | n/a | n/a | 1.56x | 0.148 |
| sqlite | 1 | system_malloc | n/a | 293834.41 | 1.00x | n/a | 3648 / 4359 / 5989 | 5.76 | n/a | n/a | n/a | n/a | 1.02x | 0.007 |
| sqlite | 1 | memguard | performance | 207463.53 | 0.71x | n/a | 5018 / 5763 / 8547 | 13.17 | 1.69 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_thread_cache | performance | 202055.51 | 0.69x | 0.97x | 5152 / 5908 / 8925 | 13.12 | 1.69 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_balanced | balanced | 17442.62 | 0.06x | n/a | 59191 / 75362 / 119795 | 28.27 | 17.21 | 0.15 | n/a | n/a | 1.05x | 0.013 |
| sqlite | 1 | mimalloc | n/a | 292903.00 | 1.00x | n/a | 3639 / 5845 / 8369 | 7.59 | n/a | n/a | n/a | n/a | 1.44x | 0.124 |
| sqlite | 1 | jemalloc | n/a | 309675.14 | 1.05x | n/a | 3476 / 4203 / 5570 | 6.71 | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | scudo | n/a | 228231.11 | 0.78x | n/a | 4171 / 6666 / 14973 | 8.82 | n/a | n/a | n/a | n/a | 1.22x | 0.068 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
