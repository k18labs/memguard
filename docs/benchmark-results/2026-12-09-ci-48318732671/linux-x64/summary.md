# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 47503060.98 | 1.00x | n/a | 41 / 76 / 91 | 5.14 | n/a | n/a | n/a | n/a | n/a | 1.41x | 0.119 |
| pair | 1 | memguard | performance | 5722933.88 | 0.12x | n/a | 199 / 224 / 282 | 11.24 | 1.38 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| pair | 1 | memguard_thread_cache | performance | 5782088.13 | 0.12x | 1.01x | 196 / 219 / 270 | 11.24 | 1.38 | 0.00 | n/a | n/a | n/a | 1.01x | 0.005 |
| pair | 1 | memguard_balanced | balanced | 636479.42 | 0.01x | n/a | 684 / 6767 / 8418 | 20.09 | 29.44 | 0.04 | n/a | n/a | n/a | 1.01x | 0.003 |
| pair | 1 | mimalloc | n/a | 51093398.73 | 1.08x | n/a | 49 / 74 / 131 | 5.14 | n/a | n/a | n/a | n/a | n/a | 1.52x | 0.141 |
| pair | 1 | jemalloc | n/a | 17646628.04 | 0.37x | n/a | 52 / 74 / 97 | 5.91 | n/a | n/a | n/a | n/a | n/a | 1.14x | 0.038 |
| pair | 1 | scudo | n/a | 27526146.74 | 0.58x | n/a | 63 / 103 / 125 | 5.38 | n/a | n/a | n/a | n/a | n/a | 1.64x | 0.136 |
| pair | 4 | system_malloc | n/a | 104867490.09 | 1.00x | n/a | 54 / 93 / 129 | 5.13 | n/a | n/a | n/a | n/a | n/a | 1.52x | 0.163 |
| pair | 4 | memguard | performance | 3920592.73 | 0.04x | n/a | 855 / 2335 / 5657 | 11.46 | 5.50 | 3.00 | n/a | n/a | n/a | 1.19x | 0.053 |
| pair | 4 | memguard_thread_cache | performance | 3641640.80 | 0.03x | 0.93x | 725 / 3654 / 9288 | 11.50 | 5.44 | 3.00 | n/a | n/a | n/a | 1.46x | 0.116 |
| pair | 4 | memguard_balanced | balanced | 225657.25 | 0.00x | n/a | 3263 / 138285 / 254130 | 24.54 | 29.58 | 0.24 | n/a | n/a | n/a | 1.02x | 0.007 |
| pair | 4 | mimalloc | n/a | 95447705.22 | 0.91x | n/a | 61 / 94 / 162 | 5.35 | n/a | n/a | n/a | n/a | n/a | 1.34x | 0.084 |
| pair | 4 | jemalloc | n/a | 32492371.20 | 0.31x | n/a | 74 / 506 / 1725 | 7.43 | n/a | n/a | n/a | n/a | n/a | 1.58x | 0.155 |
| pair | 4 | scudo | n/a | 42227750.30 | 0.40x | n/a | 92 / 128 / 216 | 5.43 | n/a | n/a | n/a | n/a | n/a | 1.32x | 0.088 |
| churn | 1 | system_malloc | n/a | 33643747.37 | 1.00x | n/a | 52 / 85 / 95 | 5.18 | n/a | n/a | n/a | n/a | n/a | 1.49x | 0.150 |
| churn | 1 | memguard | performance | 5706495.53 | 0.17x | n/a | 201 / 266 / 291 | 11.48 | 1.38 | 0.00 | n/a | n/a | n/a | 1.16x | 0.047 |
| churn | 1 | memguard_thread_cache | performance | 5747740.02 | 0.17x | 1.01x | 200 / 229 / 265 | 11.48 | 1.38 | 0.00 | n/a | n/a | n/a | 1.01x | 0.002 |
| churn | 1 | memguard_balanced | balanced | 491822.30 | 0.01x | n/a | 675 / 10071 / 12901 | 20.19 | 29.44 | 0.04 | n/a | n/a | n/a | 1.02x | 0.006 |
| churn | 1 | mimalloc | n/a | 36249089.24 | 1.08x | n/a | 58 / 86 / 144 | 5.18 | n/a | n/a | n/a | n/a | n/a | 1.36x | 0.095 |
| churn | 1 | jemalloc | n/a | 14224137.99 | 0.42x | n/a | 66 / 82 / 124 | 5.79 | n/a | n/a | n/a | n/a | n/a | 1.58x | 0.197 |
| churn | 1 | scudo | n/a | 18659109.73 | 0.55x | n/a | 89 / 103 / 116 | 5.32 | n/a | n/a | n/a | n/a | n/a | 1.37x | 0.088 |
| churn | 4 | system_malloc | n/a | 65841128.65 | 1.00x | n/a | 55 / 95 / 148 | 5.04 | n/a | n/a | n/a | n/a | n/a | 2.35x | 0.361 |
| churn | 4 | memguard | performance | 3776552.39 | 0.06x | n/a | 690 / 1700 / 2767 | 11.58 | 5.50 | 3.00 | n/a | n/a | n/a | 1.19x | 0.057 |
| churn | 4 | memguard_thread_cache | performance | 3635846.44 | 0.06x | 0.96x | 608 / 2204 / 7377 | 11.59 | 5.50 | 3.00 | n/a | n/a | n/a | 1.20x | 0.067 |
| churn | 4 | memguard_balanced | balanced | 258141.52 | 0.00x | n/a | 2720 / 97754 / 216077 | 24.82 | 29.69 | 0.48 | n/a | n/a | n/a | 1.02x | 0.008 |
| churn | 4 | mimalloc | n/a | 63319462.68 | 0.96x | n/a | 65 / 97 / 157 | 5.42 | n/a | n/a | n/a | n/a | n/a | 1.64x | 0.134 |
| churn | 4 | jemalloc | n/a | 29572064.87 | 0.45x | n/a | 75 / 355 / 588 | 7.17 | n/a | n/a | n/a | n/a | n/a | 2.17x | 0.267 |
| churn | 4 | scudo | n/a | 33194226.01 | 0.50x | n/a | 90 / 120 / 196 | 5.46 | n/a | n/a | n/a | n/a | n/a | 1.21x | 0.065 |
| request-cache | 1 | system_malloc | n/a | 3274144.87 | 1.00x | n/a | 250 / 668 / 720 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.012 |
| request-cache | 1 | memguard | performance | 1733732.71 | 0.53x | n/a | 440 / 1024 / 1094 | 11.73 | 1.25 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| request-cache | 1 | memguard_thread_cache | performance | 1716811.64 | 0.52x | 0.99x | 454 / 985 / 1126 | 11.73 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | memguard_balanced | balanced | 141347.03 | 0.04x | n/a | 5755 / 16877 / 21387 | 14.09 | 3.74 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 1 | mimalloc | n/a | 3206792.45 | 0.98x | n/a | 270 / 690 / 803 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.066 |
| request-cache | 1 | jemalloc | n/a | 3229406.30 | 0.99x | n/a | 259 / 674 / 741 | 5.67 | n/a | n/a | n/a | n/a | n/a | 1.03x | 0.010 |
| request-cache | 1 | scudo | n/a | 2871044.78 | 0.88x | n/a | 317 / 747 / 906 | 5.41 | n/a | n/a | n/a | n/a | n/a | 1.31x | 0.106 |
| request-cache | 4 | system_malloc | n/a | 9259317.99 | 1.00x | n/a | 566 / 816 / 867 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.52x | 0.144 |
| request-cache | 4 | memguard | performance | 1720568.24 | 0.19x | n/a | 2060 / 4425 / 8532 | 12.05 | 5.00 | 3.00 | n/a | n/a | n/a | 1.29x | 0.085 |
| request-cache | 4 | memguard_thread_cache | performance | 1823077.38 | 0.20x | 1.06x | 2150 / 4137 / 9189 | 12.09 | 5.00 | 3.00 | n/a | n/a | n/a | 1.15x | 0.047 |
| request-cache | 4 | memguard_balanced | balanced | 86382.48 | 0.01x | n/a | 17790 / 283319 / 560042 | 14.35 | 4.75 | 0.00 | n/a | n/a | n/a | 1.02x | 0.008 |
| request-cache | 4 | mimalloc | n/a | 7026107.58 | 0.76x | n/a | 581 / 843 / 949 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.060 |
| request-cache | 4 | jemalloc | n/a | 7345904.23 | 0.79x | n/a | 576 / 831 / 891 | 6.00 | n/a | n/a | n/a | n/a | n/a | 1.54x | 0.150 |
| request-cache | 4 | scudo | n/a | 6062541.11 | 0.65x | n/a | 653 / 936 / 1087 | 5.55 | n/a | n/a | n/a | n/a | n/a | 1.25x | 0.072 |
| route-index | 1 | system_malloc | n/a | 2559107.06 | 1.00x | n/a | 861 / 1269 / 2784 | 5.03 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| route-index | 1 | memguard | performance | 1570763.32 | 0.61x | n/a | 1074 / 2091 / 3216 | 12.75 | 1.81 | 0.00 | n/a | n/a | n/a | 1.08x | 0.024 |
| route-index | 1 | memguard_thread_cache | performance | 1561188.48 | 0.61x | 0.99x | 1104 / 2109 / 3297 | 12.74 | 1.81 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| route-index | 1 | memguard_balanced | balanced | 160635.43 | 0.06x | n/a | 8147 / 13324 / 18039 | 14.86 | 4.33 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| route-index | 1 | mimalloc | n/a | 2231620.57 | 0.87x | n/a | 921 / 1414 / 2625 | 5.34 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.070 |
| route-index | 1 | jemalloc | n/a | 2489883.60 | 0.97x | n/a | 879 / 1277 / 2247 | 5.80 | n/a | n/a | n/a | n/a | n/a | 1.06x | 0.019 |
| route-index | 1 | scudo | n/a | 2322356.02 | 0.91x | n/a | 920 / 1371 / 2577 | 5.80 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.057 |
| route-index | 4 | system_malloc | n/a | 5708025.23 | 1.00x | n/a | 315 / 1249 / 1551 | 5.72 | n/a | n/a | n/a | n/a | n/a | 1.60x | 0.176 |
| route-index | 4 | memguard | performance | 2211507.71 | 0.39x | n/a | 677 / 3087 / 5758 | 13.94 | 6.38 | 3.00 | n/a | n/a | n/a | 1.33x | 0.104 |
| route-index | 4 | memguard_thread_cache | performance | 2136614.15 | 0.37x | 0.97x | 694 / 3254 / 6148 | 13.96 | 6.38 | 3.00 | n/a | n/a | n/a | 1.27x | 0.075 |
| route-index | 4 | memguard_balanced | balanced | 59257.09 | 0.01x | n/a | 12399 / 309532 / 957056 | 27.21 | 8.94 | 0.00 | n/a | n/a | n/a | 1.02x | 0.005 |
| route-index | 4 | mimalloc | n/a | 5468764.37 | 0.96x | n/a | 314 / 1265 / 1555 | 6.35 | n/a | n/a | n/a | n/a | n/a | 1.14x | 0.049 |
| route-index | 4 | jemalloc | n/a | 5216703.49 | 0.91x | n/a | 320 / 1263 / 1544 | 6.93 | n/a | n/a | n/a | n/a | n/a | 1.71x | 0.193 |
| route-index | 4 | scudo | n/a | 4942430.87 | 0.87x | n/a | 345 / 1347 / 1768 | 6.91 | n/a | n/a | n/a | n/a | n/a | 1.16x | 0.046 |
| fragmentation | 1 | system_malloc | n/a | 14385860.43 | 1.00x | n/a | 68 / 90 / 107 | 6.25 | n/a | n/a | n/a | n/a | 4096 | 1.25x | 0.075 |
| fragmentation | 1 | memguard | performance | 5022491.97 | 0.35x | n/a | 144 / 200 / 258 | 13.84 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.15x | 0.043 |
| fragmentation | 1 | memguard_thread_cache | performance | 5334043.12 | 0.37x | 1.06x | 140 / 167 / 203 | 13.82 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.08x | 0.025 |
| fragmentation | 1 | memguard_balanced | balanced | 161368.06 | 0.01x | n/a | 6662 / 9796 / 12102 | 47.23 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.02x | 0.007 |
| fragmentation | 1 | mimalloc | n/a | 9996076.54 | 0.69x | n/a | 56 / 74 / 96 | 8.85 | n/a | n/a | n/a | n/a | 625664 | 1.24x | 0.072 |
| fragmentation | 1 | jemalloc | n/a | 8590375.26 | 0.60x | n/a | 57 / 81 / 301 | 8.54 | n/a | n/a | n/a | n/a | 291840 | 1.42x | 0.099 |
| fragmentation | 1 | scudo | n/a | 6239984.82 | 0.43x | n/a | 56 / 89 / 103 | 7.93 | n/a | n/a | n/a | n/a | n/a | 1.66x | 0.154 |
| sqlite | 1 | system_malloc | n/a | 295356.64 | 1.00x | n/a | 3658 / 4365 / 5853 | 5.72 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| sqlite | 1 | memguard | performance | 208037.73 | 0.70x | n/a | 5021 / 5760 / 8248 | 13.17 | 1.69 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_thread_cache | performance | 202142.74 | 0.68x | 0.97x | 5165 / 5924 / 8845 | 13.14 | 1.69 | 0.00 | n/a | n/a | n/a | 1.01x | 0.002 |
| sqlite | 1 | memguard_balanced | balanced | 17872.50 | 0.06x | n/a | 57654 / 72423 / 112796 | 28.22 | 17.21 | 0.15 | n/a | n/a | n/a | 1.03x | 0.008 |
| sqlite | 1 | mimalloc | n/a | 296924.82 | 1.01x | n/a | 3568 / 5563 / 7466 | 7.83 | n/a | n/a | n/a | n/a | n/a | 1.27x | 0.093 |
| sqlite | 1 | jemalloc | n/a | 308699.57 | 1.05x | n/a | 3490 / 4224 / 5594 | 6.72 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.005 |
| sqlite | 1 | scudo | n/a | 240749.25 | 0.82x | n/a | 4128 / 6214 / 12718 | 8.86 | n/a | n/a | n/a | n/a | n/a | 1.09x | 0.029 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
