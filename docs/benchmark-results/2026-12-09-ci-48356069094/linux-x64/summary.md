# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 49045392.74 | 1.00x | n/a | 40 / 77 / 95 | 5.19 | n/a | n/a | n/a | n/a | n/a | 1.50x | 0.128 |
| pair | 1 | memguard | performance | 6020788.22 | 0.12x | n/a | 190 / 214 / 291 | 11.38 | 1.38 | 0.00 | n/a | n/a | n/a | 1.04x | 0.012 |
| pair | 1 | memguard_thread_cache | performance | 6080556.92 | 0.12x | 1.01x | 186 / 204 / 262 | 11.38 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| pair | 1 | memguard_balanced | balanced | 662987.56 | 0.01x | n/a | 626 / 6791 / 8151 | 20.25 | 29.44 | 0.04 | n/a | n/a | n/a | 1.02x | 0.005 |
| pair | 1 | mimalloc | n/a | 40895396.53 | 0.83x | n/a | 53 / 82 / 140 | 5.19 | n/a | n/a | n/a | n/a | n/a | 1.61x | 0.148 |
| pair | 1 | jemalloc | n/a | 18560615.02 | 0.38x | n/a | 52 / 71 / 85 | 5.88 | n/a | n/a | n/a | n/a | n/a | 1.10x | 0.028 |
| pair | 1 | scudo | n/a | 26140384.06 | 0.53x | n/a | 69 / 111 / 148 | 5.37 | n/a | n/a | n/a | n/a | n/a | 1.63x | 0.187 |
| pair | 4 | system_malloc | n/a | 89434528.95 | 1.00x | n/a | 53 / 93 / 141 | 5.00 | n/a | n/a | n/a | n/a | n/a | 1.63x | 0.209 |
| pair | 4 | memguard | performance | 4160426.61 | 0.05x | n/a | 834 / 2126 / 5112 | 11.54 | 5.50 | 3.00 | n/a | n/a | n/a | 1.08x | 0.024 |
| pair | 4 | memguard_thread_cache | performance | 3842464.49 | 0.04x | 0.92x | 728 / 3026 / 6926 | 11.59 | 5.44 | 3.00 | n/a | n/a | n/a | 1.41x | 0.112 |
| pair | 4 | memguard_balanced | balanced | 245850.97 | 0.00x | n/a | 2921 / 128542 / 243765 | 24.54 | 29.70 | 0.26 | n/a | n/a | n/a | 1.01x | 0.004 |
| pair | 4 | mimalloc | n/a | 104250895.42 | 1.17x | n/a | 60 / 90 / 157 | 5.34 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.053 |
| pair | 4 | jemalloc | n/a | 31157143.19 | 0.35x | n/a | 74 / 503 / 1664 | 7.44 | n/a | n/a | n/a | n/a | n/a | 1.58x | 0.172 |
| pair | 4 | scudo | n/a | 44748170.16 | 0.50x | n/a | 91 / 129 / 193 | 5.45 | n/a | n/a | n/a | n/a | n/a | 1.25x | 0.069 |
| churn | 1 | system_malloc | n/a | 33820695.19 | 1.00x | n/a | 51 / 84 / 113 | 5.15 | n/a | n/a | n/a | n/a | n/a | 1.50x | 0.154 |
| churn | 1 | memguard | performance | 6000764.98 | 0.18x | n/a | 191 / 265 / 294 | 11.53 | 1.38 | 0.00 | n/a | n/a | n/a | 1.36x | 0.095 |
| churn | 1 | memguard_thread_cache | performance | 6036240.68 | 0.18x | 1.01x | 190 / 213 / 263 | 11.55 | 1.38 | 0.00 | n/a | n/a | n/a | 1.01x | 0.002 |
| churn | 1 | memguard_balanced | balanced | 524867.07 | 0.02x | n/a | 625 / 9545 / 11236 | 20.27 | 29.44 | 0.04 | n/a | n/a | n/a | 1.02x | 0.005 |
| churn | 1 | mimalloc | n/a | 35929793.90 | 1.06x | n/a | 56 / 86 / 131 | 5.15 | n/a | n/a | n/a | n/a | n/a | 1.60x | 0.155 |
| churn | 1 | jemalloc | n/a | 14317823.03 | 0.42x | n/a | 66 / 74 / 122 | 5.68 | n/a | n/a | n/a | n/a | n/a | 1.59x | 0.187 |
| churn | 1 | scudo | n/a | 18967115.38 | 0.56x | n/a | 86 / 99 / 113 | 5.27 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.062 |
| churn | 4 | system_malloc | n/a | 65943682.12 | 1.00x | n/a | 55 / 106 / 147 | 5.02 | n/a | n/a | n/a | n/a | n/a | 2.41x | 0.358 |
| churn | 4 | memguard | performance | 4150088.58 | 0.06x | n/a | 676 / 1370 / 2178 | 11.79 | 5.50 | 3.00 | n/a | n/a | n/a | 1.16x | 0.044 |
| churn | 4 | memguard_thread_cache | performance | 3866465.92 | 0.06x | 0.93x | 615 / 1814 / 5070 | 11.77 | 5.50 | 3.00 | n/a | n/a | n/a | 1.23x | 0.077 |
| churn | 4 | memguard_balanced | balanced | 267017.82 | 0.00x | n/a | 3199 / 105963 / 236031 | 24.95 | 29.63 | 0.50 | n/a | n/a | n/a | 1.02x | 0.009 |
| churn | 4 | mimalloc | n/a | 68930214.28 | 1.05x | n/a | 63 / 90 / 134 | 5.35 | n/a | n/a | n/a | n/a | n/a | 1.75x | 0.175 |
| churn | 4 | jemalloc | n/a | 28034726.76 | 0.43x | n/a | 74 / 347 / 448 | 7.17 | n/a | n/a | n/a | n/a | n/a | 1.69x | 0.213 |
| churn | 4 | scudo | n/a | 33298665.26 | 0.50x | n/a | 89 / 116 / 173 | 5.43 | n/a | n/a | n/a | n/a | n/a | 1.53x | 0.150 |
| request-cache | 1 | system_malloc | n/a | 3328168.02 | 1.00x | n/a | 245 / 662 / 712 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.011 |
| request-cache | 1 | memguard | performance | 1738652.93 | 0.52x | n/a | 454 / 1031 / 1091 | 11.84 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 1 | memguard_thread_cache | performance | 1730758.26 | 0.52x | 1.00x | 475 / 995 / 1134 | 11.84 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 1 | memguard_balanced | balanced | 145146.22 | 0.04x | n/a | 5656 / 16684 / 21290 | 14.24 | 3.74 | 0.00 | n/a | n/a | n/a | 1.00x | 0.001 |
| request-cache | 1 | mimalloc | n/a | 3277142.57 | 0.98x | n/a | 275 / 697 / 818 | 5.19 | n/a | n/a | n/a | n/a | n/a | 1.26x | 0.093 |
| request-cache | 1 | jemalloc | n/a | 3261481.38 | 0.98x | n/a | 249 / 666 / 724 | 5.65 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.016 |
| request-cache | 1 | scudo | n/a | 2862721.89 | 0.86x | n/a | 312 / 742 / 883 | 5.37 | n/a | n/a | n/a | n/a | n/a | 1.30x | 0.098 |
| request-cache | 4 | system_malloc | n/a | 9760694.13 | 1.00x | n/a | 562 / 809 / 870 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.55x | 0.167 |
| request-cache | 4 | memguard | performance | 2027841.04 | 0.21x | n/a | 2044 / 3649 / 7127 | 12.12 | 5.00 | 3.00 | n/a | n/a | n/a | 1.24x | 0.065 |
| request-cache | 4 | memguard_thread_cache | performance | 1841179.15 | 0.19x | 0.91x | 2134 / 3986 / 7473 | 12.27 | 5.00 | 3.00 | n/a | n/a | n/a | 1.29x | 0.089 |
| request-cache | 4 | memguard_balanced | balanced | 92734.13 | 0.01x | n/a | 15417 / 277238 / 613261 | 14.48 | 4.79 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 4 | mimalloc | n/a | 7085194.29 | 0.73x | n/a | 568 / 835 / 956 | 5.23 | n/a | n/a | n/a | n/a | n/a | 1.23x | 0.060 |
| request-cache | 4 | jemalloc | n/a | 7397063.30 | 0.76x | n/a | 558 / 820 / 888 | 6.01 | n/a | n/a | n/a | n/a | n/a | 1.50x | 0.137 |
| request-cache | 4 | scudo | n/a | 5631195.65 | 0.58x | n/a | 654 / 926 / 1067 | 7.04 | n/a | n/a | n/a | n/a | n/a | 1.05x | 0.018 |
| route-index | 1 | system_malloc | n/a | 2558904.05 | 1.00x | n/a | 868 / 1275 / 2647 | 5.19 | n/a | n/a | n/a | n/a | n/a | 1.07x | 0.024 |
| route-index | 1 | memguard | performance | 1592667.23 | 0.62x | n/a | 1086 / 2107 / 3070 | 12.88 | 1.81 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 1 | memguard_thread_cache | performance | 1584477.95 | 0.62x | 0.99x | 1124 / 2110 / 3200 | 12.86 | 1.81 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| route-index | 1 | memguard_balanced | balanced | 164857.02 | 0.06x | n/a | 7940 / 12901 / 17844 | 15.00 | 4.33 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| route-index | 1 | mimalloc | n/a | 2557845.35 | 1.00x | n/a | 886 / 1327 / 2415 | 5.23 | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.077 |
| route-index | 1 | jemalloc | n/a | 2533748.90 | 0.99x | n/a | 863 / 1262 / 1938 | 5.76 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.014 |
| route-index | 1 | scudo | n/a | 2339176.91 | 0.91x | n/a | 920 / 1383 / 2618 | 5.69 | n/a | n/a | n/a | n/a | n/a | 1.21x | 0.061 |
| route-index | 4 | system_malloc | n/a | 5611549.07 | 1.00x | n/a | 313 / 1253 / 1556 | 5.81 | n/a | n/a | n/a | n/a | n/a | 1.66x | 0.226 |
| route-index | 4 | memguard | performance | 2209785.49 | 0.39x | n/a | 696 / 2983 / 5617 | 14.09 | 6.38 | 3.00 | n/a | n/a | n/a | 1.54x | 0.134 |
| route-index | 4 | memguard_thread_cache | performance | 2196200.36 | 0.39x | 0.99x | 700 / 3115 / 5860 | 14.10 | 6.38 | 3.00 | n/a | n/a | n/a | 1.06x | 0.019 |
| route-index | 4 | memguard_balanced | balanced | 61998.63 | 0.01x | n/a | 11149 / 254279 / 1013230 | 27.38 | 8.80 | 0.00 | n/a | n/a | n/a | 1.03x | 0.009 |
| route-index | 4 | mimalloc | n/a | 5742189.47 | 1.02x | n/a | 313 / 1260 / 1550 | 6.36 | n/a | n/a | n/a | n/a | n/a | 1.48x | 0.114 |
| route-index | 4 | jemalloc | n/a | 5368827.01 | 0.96x | n/a | 318 / 1261 / 1544 | 6.88 | n/a | n/a | n/a | n/a | n/a | 1.78x | 0.204 |
| route-index | 4 | scudo | n/a | 4952931.36 | 0.88x | n/a | 344 / 1344 / 1770 | 6.87 | n/a | n/a | n/a | n/a | n/a | 1.32x | 0.088 |
| fragmentation | 1 | system_malloc | n/a | 16433732.21 | 1.00x | n/a | 65 / 86 / 90 | 6.21 | n/a | n/a | n/a | n/a | 4096 | 1.16x | 0.052 |
| fragmentation | 1 | memguard | performance | 4836838.91 | 0.29x | n/a | 159 / 247 / 278 | 13.93 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.27x | 0.071 |
| fragmentation | 1 | memguard_thread_cache | performance | 5013493.82 | 0.31x | 1.04x | 157 / 178 / 203 | 13.93 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.06x | 0.020 |
| fragmentation | 1 | memguard_balanced | balanced | 175070.64 | 0.01x | n/a | 6043 / 8953 / 11267 | 47.33 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.02x | 0.007 |
| fragmentation | 1 | mimalloc | n/a | 11034184.46 | 0.67x | n/a | 56 / 73 / 84 | 8.84 | n/a | n/a | n/a | n/a | 625664 | 1.24x | 0.065 |
| fragmentation | 1 | jemalloc | n/a | 8767519.15 | 0.53x | n/a | 51 / 79 / 296 | 8.51 | n/a | n/a | n/a | n/a | 291840 | 1.11x | 0.034 |
| fragmentation | 1 | scudo | n/a | 5945630.18 | 0.36x | n/a | 73 / 106 / 131 | 7.89 | n/a | n/a | n/a | n/a | n/a | 1.50x | 0.138 |
| sqlite | 1 | system_malloc | n/a | 297023.03 | 1.00x | n/a | 3628 / 4317 / 5711 | 5.75 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| sqlite | 1 | memguard | performance | 209693.79 | 0.71x | n/a | 4971 / 5720 / 8474 | 13.30 | 1.69 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_thread_cache | performance | 205593.35 | 0.69x | 0.98x | 5086 / 5827 / 8188 | 13.31 | 1.69 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| sqlite | 1 | memguard_balanced | balanced | 19142.17 | 0.06x | n/a | 53801 / 68451 / 103539 | 28.45 | 17.21 | 0.15 | n/a | n/a | n/a | 1.02x | 0.007 |
| sqlite | 1 | mimalloc | n/a | 294033.94 | 0.99x | n/a | 3704 / 5745 / 9417 | 7.91 | n/a | n/a | n/a | n/a | n/a | 1.38x | 0.125 |
| sqlite | 1 | jemalloc | n/a | 312018.49 | 1.05x | n/a | 3468 / 4185 / 5374 | 6.69 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| sqlite | 1 | scudo | n/a | 247014.96 | 0.83x | n/a | 4081 / 6165 / 14034 | 8.77 | n/a | n/a | n/a | n/a | n/a | 1.14x | 0.042 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
