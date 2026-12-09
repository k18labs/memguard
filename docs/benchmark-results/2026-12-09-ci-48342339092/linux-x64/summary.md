# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 46644097.14 | 1.00x | n/a | 41 / 81 / 130 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.42x | 0.154 |
| pair | 1 | memguard | performance | 5721001.03 | 0.12x | n/a | 198 / 226 / 303 | 11.24 | 1.38 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| pair | 1 | memguard_thread_cache | performance | 5738040.05 | 0.12x | 1.00x | 197 / 226 / 304 | 11.24 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| pair | 1 | memguard_balanced | balanced | 622761.03 | 0.01x | n/a | 691 / 7019 / 8972 | 20.12 | 29.44 | 0.04 | n/a | n/a | n/a | 1.02x | 0.008 |
| pair | 1 | mimalloc | n/a | 51086011.99 | 1.10x | n/a | 46 / 69 / 127 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.96x | 0.179 |
| pair | 1 | jemalloc | n/a | 17387101.21 | 0.37x | n/a | 52 / 74 / 118 | 5.92 | n/a | n/a | n/a | n/a | n/a | 1.37x | 0.085 |
| pair | 1 | scudo | n/a | 25930704.86 | 0.56x | n/a | 67 / 109 / 145 | 5.38 | n/a | n/a | n/a | n/a | n/a | 1.63x | 0.181 |
| pair | 4 | system_malloc | n/a | 89647666.74 | 1.00x | n/a | 54 / 92 / 142 | 5.01 | n/a | n/a | n/a | n/a | n/a | 1.54x | 0.163 |
| pair | 4 | memguard | performance | 3730787.79 | 0.04x | n/a | 905 / 2533 / 6602 | 11.48 | 5.50 | 3.00 | n/a | n/a | n/a | 1.14x | 0.038 |
| pair | 4 | memguard_thread_cache | performance | 3474755.76 | 0.04x | 0.93x | 774 / 4982 / 9880 | 11.46 | 5.44 | 3.00 | n/a | n/a | n/a | 1.41x | 0.127 |
| pair | 4 | memguard_balanced | balanced | 214529.83 | 0.00x | n/a | 3617 / 148472 / 271126 | 24.38 | 29.57 | 0.26 | n/a | n/a | n/a | 1.03x | 0.009 |
| pair | 4 | mimalloc | n/a | 99538960.42 | 1.11x | n/a | 61 / 92 / 161 | 5.35 | n/a | n/a | n/a | n/a | n/a | 1.38x | 0.110 |
| pair | 4 | jemalloc | n/a | 31417224.31 | 0.35x | n/a | 74 / 509 / 1676 | 7.55 | n/a | n/a | n/a | n/a | n/a | 1.52x | 0.159 |
| pair | 4 | scudo | n/a | 44024962.37 | 0.49x | n/a | 91 / 135 / 210 | 5.38 | n/a | n/a | n/a | n/a | n/a | 1.15x | 0.048 |
| churn | 1 | system_malloc | n/a | 33790947.24 | 1.00x | n/a | 51 / 85 / 114 | 5.15 | n/a | n/a | n/a | n/a | n/a | 1.51x | 0.161 |
| churn | 1 | memguard | performance | 5748116.00 | 0.17x | n/a | 198 / 232 / 288 | 11.41 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| churn | 1 | memguard_thread_cache | performance | 5765193.03 | 0.17x | 1.00x | 206 / 273 / 300 | 11.45 | 1.38 | 0.00 | n/a | n/a | n/a | 1.22x | 0.064 |
| churn | 1 | memguard_balanced | balanced | 484671.65 | 0.01x | n/a | 686 / 10275 / 12735 | 20.24 | 29.44 | 0.04 | n/a | n/a | n/a | 1.04x | 0.010 |
| churn | 1 | mimalloc | n/a | 41258312.52 | 1.22x | n/a | 53 / 87 / 160 | 5.15 | n/a | n/a | n/a | n/a | n/a | 1.61x | 0.158 |
| churn | 1 | jemalloc | n/a | 14356900.93 | 0.42x | n/a | 63 / 77 / 135 | 5.75 | n/a | n/a | n/a | n/a | n/a | 1.59x | 0.196 |
| churn | 1 | scudo | n/a | 18615461.98 | 0.55x | n/a | 88 / 104 / 159 | 5.26 | n/a | n/a | n/a | n/a | n/a | 1.06x | 0.018 |
| churn | 4 | system_malloc | n/a | 65911806.21 | 1.00x | n/a | 55 / 105 / 167 | 5.16 | n/a | n/a | n/a | n/a | n/a | 1.98x | 0.325 |
| churn | 4 | memguard | performance | 3673072.12 | 0.06x | n/a | 699 / 1629 / 2777 | 11.49 | 5.50 | 3.00 | n/a | n/a | n/a | 1.23x | 0.063 |
| churn | 4 | memguard_thread_cache | performance | 3440540.64 | 0.05x | 0.94x | 575 / 2202 / 6698 | 11.60 | 5.50 | 3.00 | n/a | n/a | n/a | 1.18x | 0.063 |
| churn | 4 | memguard_balanced | balanced | 238949.16 | 0.00x | n/a | 2884 / 105644 / 245425 | 24.76 | 29.59 | 0.49 | n/a | n/a | n/a | 1.05x | 0.014 |
| churn | 4 | mimalloc | n/a | 64122941.63 | 0.97x | n/a | 64 / 103 / 173 | 5.41 | n/a | n/a | n/a | n/a | n/a | 1.32x | 0.097 |
| churn | 4 | jemalloc | n/a | 30575803.53 | 0.46x | n/a | 74 / 352 / 490 | 7.17 | n/a | n/a | n/a | n/a | n/a | 1.45x | 0.142 |
| churn | 4 | scudo | n/a | 32032143.62 | 0.49x | n/a | 89 / 135 / 219 | 5.38 | n/a | n/a | n/a | n/a | n/a | 1.34x | 0.094 |
| request-cache | 1 | system_malloc | n/a | 3359629.38 | 1.00x | n/a | 243 / 660 / 709 | 5.16 | n/a | n/a | n/a | n/a | n/a | 1.03x | 0.009 |
| request-cache | 1 | memguard | performance | 1731112.58 | 0.52x | n/a | 441 / 1023 / 1085 | 11.76 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.005 |
| request-cache | 1 | memguard_thread_cache | performance | 1720089.67 | 0.51x | 0.99x | 454 / 978 / 1118 | 11.73 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.005 |
| request-cache | 1 | memguard_balanced | balanced | 140169.08 | 0.04x | n/a | 5763 / 16846 / 21285 | 14.11 | 3.74 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 1 | mimalloc | n/a | 2667472.31 | 0.79x | n/a | 294 / 737 / 868 | 5.23 | n/a | n/a | n/a | n/a | n/a | 1.29x | 0.103 |
| request-cache | 1 | jemalloc | n/a | 3222394.66 | 0.96x | n/a | 257 / 671 / 737 | 5.67 | n/a | n/a | n/a | n/a | n/a | 1.02x | 0.007 |
| request-cache | 1 | scudo | n/a | 2827915.62 | 0.84x | n/a | 321 / 758 / 901 | 5.41 | n/a | n/a | n/a | n/a | n/a | 1.30x | 0.105 |
| request-cache | 4 | system_malloc | n/a | 7815671.15 | 1.00x | n/a | 553 / 806 / 868 | 5.00 | n/a | n/a | n/a | n/a | n/a | 1.53x | 0.168 |
| request-cache | 4 | memguard | performance | 1884405.73 | 0.24x | n/a | 2113 / 4014 / 7732 | 12.05 | 5.00 | 3.00 | n/a | n/a | n/a | 1.36x | 0.094 |
| request-cache | 4 | memguard_thread_cache | performance | 1780335.49 | 0.23x | 0.94x | 2209 / 4416 / 9225 | 12.12 | 5.00 | 3.00 | n/a | n/a | n/a | 1.38x | 0.100 |
| request-cache | 4 | memguard_balanced | balanced | 84309.47 | 0.01x | n/a | 19766 / 306067 / 541875 | 14.38 | 4.77 | 0.00 | n/a | n/a | n/a | 1.01x | 0.005 |
| request-cache | 4 | mimalloc | n/a | 7018167.86 | 0.90x | n/a | 577 / 839 / 935 | 5.13 | n/a | n/a | n/a | n/a | n/a | 1.11x | 0.041 |
| request-cache | 4 | jemalloc | n/a | 7075291.90 | 0.91x | n/a | 575 / 827 / 897 | 5.93 | n/a | n/a | n/a | n/a | n/a | 1.53x | 0.169 |
| request-cache | 4 | scudo | n/a | 5772196.01 | 0.74x | n/a | 652 / 939 / 1130 | 5.52 | n/a | n/a | n/a | n/a | n/a | 1.19x | 0.056 |
| route-index | 1 | system_malloc | n/a | 2523713.12 | 1.00x | n/a | 868 / 1279 / 2812 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.09x | 0.030 |
| route-index | 1 | memguard | performance | 1564637.69 | 0.62x | n/a | 1078 / 2100 / 3154 | 12.74 | 1.81 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| route-index | 1 | memguard_thread_cache | performance | 1551158.73 | 0.61x | 0.99x | 1118 / 2127 / 3264 | 12.73 | 1.81 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 1 | memguard_balanced | balanced | 158192.57 | 0.06x | n/a | 8258 / 13482 / 18438 | 14.83 | 4.33 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| route-index | 1 | mimalloc | n/a | 2492672.79 | 0.99x | n/a | 899 / 1348 / 2724 | 5.34 | n/a | n/a | n/a | n/a | n/a | 1.16x | 0.057 |
| route-index | 1 | jemalloc | n/a | 2476266.53 | 0.98x | n/a | 877 / 1280 / 2143 | 5.79 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.014 |
| route-index | 1 | scudo | n/a | 2286359.43 | 0.91x | n/a | 927 / 1397 / 2822 | 5.80 | n/a | n/a | n/a | n/a | n/a | 1.18x | 0.052 |
| route-index | 4 | system_malloc | n/a | 5618688.54 | 1.00x | n/a | 311 / 1231 / 1514 | 5.79 | n/a | n/a | n/a | n/a | n/a | 1.68x | 0.187 |
| route-index | 4 | memguard | performance | 2127440.49 | 0.38x | n/a | 716 / 3203 / 6159 | 13.98 | 6.38 | 3.00 | n/a | n/a | n/a | 1.13x | 0.035 |
| route-index | 4 | memguard_thread_cache | performance | 2014828.38 | 0.36x | 0.95x | 697 / 3326 / 6211 | 13.99 | 6.38 | 3.00 | n/a | n/a | n/a | 1.16x | 0.045 |
| route-index | 4 | memguard_balanced | balanced | 57164.20 | 0.01x | n/a | 12983 / 332944 / 997699 | 27.20 | 8.88 | 0.00 | n/a | n/a | n/a | 1.03x | 0.011 |
| route-index | 4 | mimalloc | n/a | 5724952.94 | 1.02x | n/a | 314 / 1253 / 1528 | 6.31 | n/a | n/a | n/a | n/a | n/a | 1.22x | 0.067 |
| route-index | 4 | jemalloc | n/a | 5461582.21 | 0.97x | n/a | 319 / 1263 / 1562 | 6.96 | n/a | n/a | n/a | n/a | n/a | 1.68x | 0.194 |
| route-index | 4 | scudo | n/a | 4678657.52 | 0.83x | n/a | 342 / 1332 / 1743 | 6.84 | n/a | n/a | n/a | n/a | n/a | 1.15x | 0.043 |
| fragmentation | 1 | system_malloc | n/a | 14847931.20 | 1.00x | n/a | 65 / 86 / 94 | 6.27 | n/a | n/a | n/a | n/a | 4096 | 1.33x | 0.107 |
| fragmentation | 1 | memguard | performance | 5043008.03 | 0.34x | n/a | 140 / 183 / 257 | 13.77 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.15x | 0.043 |
| fragmentation | 1 | memguard_thread_cache | performance | 5165458.68 | 0.35x | 1.02x | 142 / 167 / 190 | 13.80 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.09x | 0.029 |
| fragmentation | 1 | memguard_balanced | balanced | 159161.26 | 0.01x | n/a | 6700 / 10311 / 12801 | 47.18 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.02x | 0.007 |
| fragmentation | 1 | mimalloc | n/a | 10285335.79 | 0.69x | n/a | 59 / 76 / 100 | 8.82 | n/a | n/a | n/a | n/a | 625664 | 1.08x | 0.026 |
| fragmentation | 1 | jemalloc | n/a | 8439000.16 | 0.57x | n/a | 56 / 87 / 309 | 8.55 | n/a | n/a | n/a | n/a | 291840 | 1.36x | 0.085 |
| fragmentation | 1 | scudo | n/a | 6290633.56 | 0.42x | n/a | 66 / 91 / 131 | 7.96 | n/a | n/a | n/a | n/a | n/a | 1.28x | 0.077 |
| sqlite | 1 | system_malloc | n/a | 295376.98 | 1.00x | n/a | 3651 / 4366 / 5840 | 5.75 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.003 |
| sqlite | 1 | memguard | performance | 207451.09 | 0.70x | n/a | 5034 / 5816 / 8633 | 13.17 | 1.69 | 0.00 | n/a | n/a | n/a | 1.02x | 0.007 |
| sqlite | 1 | memguard_thread_cache | performance | 201669.37 | 0.68x | 0.97x | 5179 / 5954 / 8255 | 13.16 | 1.69 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_balanced | balanced | 17642.70 | 0.06x | n/a | 58469 / 74470 / 116133 | 28.27 | 17.21 | 0.15 | n/a | n/a | n/a | 1.02x | 0.007 |
| sqlite | 1 | mimalloc | n/a | 294123.60 | 1.00x | n/a | 3555 / 5319 / 7794 | 7.82 | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.068 |
| sqlite | 1 | jemalloc | n/a | 310168.05 | 1.05x | n/a | 3483 / 4209 / 5513 | 6.71 | n/a | n/a | n/a | n/a | n/a | 1.03x | 0.008 |
| sqlite | 1 | scudo | n/a | 217451.26 | 0.74x | n/a | 4309 / 6714 / 15940 | 8.77 | n/a | n/a | n/a | n/a | n/a | 1.19x | 0.067 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
