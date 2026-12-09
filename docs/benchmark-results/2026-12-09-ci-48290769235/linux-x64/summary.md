# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 40551344.19 | 1.00x | 50 / 70 / 100 | 4.63 | n/a | n/a | n/a | n/a | 1.41x | 0.121 |
| pair | 1 | memguard | 5868425.44 | 0.14x | 181 / 251 / 321 | 10.93 | 1.38 | 0.00 | n/a | n/a | 1.04x | 0.014 |
| pair | 1 | mimalloc | 26461368.78 | 0.65x | 60 / 90 / 100 | 4.63 | n/a | n/a | n/a | n/a | 1.40x | 0.121 |
| pair | 1 | jemalloc | 12113864.51 | 0.30x | 50 / 90 / 110 | 5.65 | n/a | n/a | n/a | n/a | 1.77x | 0.170 |
| pair | 1 | scudo | 14636659.56 | 0.36x | 71 / 121 / 141 | 5.00 | n/a | n/a | n/a | n/a | 1.78x | 0.186 |
| pair | 4 | system_malloc | 68524133.21 | 1.00x | 61 / 101 / 121 | 4.60 | n/a | n/a | n/a | n/a | 1.49x | 0.177 |
| pair | 4 | memguard | 5570722.58 | 0.08x | 481 / 2473 / 5238 | 11.08 | 5.50 | 3.00 | n/a | n/a | 1.26x | 0.076 |
| pair | 4 | mimalloc | 61301812.96 | 0.89x | 70 / 100 / 120 | 5.04 | n/a | n/a | n/a | n/a | 1.23x | 0.066 |
| pair | 4 | jemalloc | 22441058.07 | 0.33x | 81 / 681 / 2334 | 7.30 | n/a | n/a | n/a | n/a | 1.52x | 0.155 |
| pair | 4 | scudo | 28306592.10 | 0.41x | 120 / 160 / 190 | 5.12 | n/a | n/a | n/a | n/a | 1.18x | 0.054 |
| churn | 1 | system_malloc | 35569884.69 | 1.00x | 50 / 90 / 100 | 4.63 | n/a | n/a | n/a | n/a | 1.81x | 0.218 |
| churn | 1 | memguard | 5859241.16 | 0.16x | 190 / 300 / 321 | 11.17 | 1.38 | 0.00 | n/a | n/a | 1.28x | 0.077 |
| churn | 1 | mimalloc | 24571437.28 | 0.69x | 60 / 91 / 110 | 4.63 | n/a | n/a | n/a | n/a | 1.17x | 0.046 |
| churn | 1 | jemalloc | 10540449.42 | 0.30x | 70 / 90 / 100 | 5.52 | n/a | n/a | n/a | n/a | 1.55x | 0.171 |
| churn | 1 | scudo | 11103737.00 | 0.31x | 110 / 121 / 150 | 5.16 | n/a | n/a | n/a | n/a | 1.84x | 0.209 |
| churn | 4 | system_malloc | 80522794.24 | 1.00x | 70 / 101 / 130 | 4.55 | n/a | n/a | n/a | n/a | 2.31x | 0.308 |
| churn | 4 | memguard | 4945308.78 | 0.06x | 470 / 1912 / 2994 | 11.21 | 5.50 | 3.00 | n/a | n/a | 1.12x | 0.035 |
| churn | 4 | mimalloc | 41594305.57 | 0.52x | 71 / 110 / 121 | 5.06 | n/a | n/a | n/a | n/a | 1.08x | 0.027 |
| churn | 4 | jemalloc | 20510425.00 | 0.25x | 81 / 441 / 551 | 6.87 | n/a | n/a | n/a | n/a | 1.66x | 0.209 |
| churn | 4 | scudo | 20221745.60 | 0.25x | 120 / 160 / 180 | 5.04 | n/a | n/a | n/a | n/a | 1.40x | 0.112 |
| request-cache | 1 | system_malloc | 2353276.95 | 1.00x | 321 / 911 / 981 | 4.54 | n/a | n/a | n/a | n/a | 1.04x | 0.016 |
| request-cache | 1 | memguard | 1403709.76 | 0.60x | 551 / 1272 / 1422 | 11.41 | 1.25 | 0.00 | n/a | n/a | 1.07x | 0.026 |
| request-cache | 1 | mimalloc | 2267811.38 | 0.96x | 371 / 982 / 1162 | 4.54 | n/a | n/a | n/a | n/a | 1.27x | 0.097 |
| request-cache | 1 | jemalloc | 2345575.74 | 1.00x | 330 / 912 / 982 | 5.40 | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| request-cache | 1 | scudo | 1859218.97 | 0.79x | 441 / 1072 / 1302 | 5.08 | n/a | n/a | n/a | n/a | 1.20x | 0.074 |
| request-cache | 4 | system_malloc | 6688663.23 | 1.00x | 802 / 1172 / 1242 | 4.54 | n/a | n/a | n/a | n/a | 1.49x | 0.131 |
| request-cache | 4 | memguard | 2363733.48 | 0.35x | 1602 / 3605 / 6670 | 11.80 | 5.00 | 3.00 | n/a | n/a | 1.31x | 0.104 |
| request-cache | 4 | mimalloc | 4748394.11 | 0.71x | 811 / 1182 / 1292 | 4.74 | n/a | n/a | n/a | n/a | 1.17x | 0.053 |
| request-cache | 4 | jemalloc | 5193823.49 | 0.78x | 821 / 1192 / 1282 | 5.75 | n/a | n/a | n/a | n/a | 1.56x | 0.152 |
| request-cache | 4 | scudo | 4004918.12 | 0.60x | 911 / 1312 / 1442 | 5.21 | n/a | n/a | n/a | n/a | 1.10x | 0.030 |
| route-index | 1 | system_malloc | 1830011.85 | 1.00x | 1201 / 1763 / 5779 | 4.63 | n/a | n/a | n/a | n/a | 1.08x | 0.031 |
| route-index | 1 | memguard | 1189650.73 | 0.65x | 1412 / 2574 / 4877 | 12.37 | 1.81 | 0.00 | n/a | n/a | 1.02x | 0.006 |
| route-index | 1 | mimalloc | 1756284.29 | 0.96x | 1212 / 1773 / 6349 | 4.90 | n/a | n/a | n/a | n/a | 1.04x | 0.012 |
| route-index | 1 | jemalloc | 1784412.30 | 0.98x | 1202 / 1743 / 3626 | 5.52 | n/a | n/a | n/a | n/a | 1.09x | 0.027 |
| route-index | 1 | scudo | 1586457.11 | 0.87x | 1302 / 2023 / 4627 | 5.38 | n/a | n/a | n/a | n/a | 1.19x | 0.066 |
| route-index | 4 | system_malloc | 5838915.28 | 1.00x | 411 / 1692 / 2053 | 5.50 | n/a | n/a | n/a | n/a | 1.60x | 0.134 |
| route-index | 4 | memguard | 2544819.68 | 0.44x | 631 / 2904 / 5589 | 13.67 | 6.38 | 3.00 | n/a | n/a | 1.07x | 0.023 |
| route-index | 4 | mimalloc | 4120106.46 | 0.71x | 420 / 1693 / 2043 | 6.07 | n/a | n/a | n/a | n/a | 1.23x | 0.069 |
| route-index | 4 | jemalloc | 3897126.39 | 0.67x | 421 / 1722 / 2093 | 6.68 | n/a | n/a | n/a | n/a | 1.66x | 0.187 |
| route-index | 4 | scudo | 3401781.14 | 0.58x | 451 / 1822 / 2243 | 6.68 | n/a | n/a | n/a | n/a | 1.21x | 0.059 |
| fragmentation | 1 | system_malloc | 8790532.60 | 1.00x | 70 / 110 / 120 | 5.91 | n/a | n/a | n/a | n/a | 1.35x | 0.105 |
| fragmentation | 1 | memguard | 3399743.93 | 0.39x | 191 / 250 / 291 | 13.53 | 5.00 | 4.00 | 2.49 | 0.03 | 1.06x | 0.024 |
| fragmentation | 1 | mimalloc | 5816801.02 | 0.66x | 51 / 90 / 100 | 7.91 | n/a | n/a | n/a | n/a | 1.16x | 0.043 |
| fragmentation | 1 | jemalloc | 5469210.40 | 0.62x | 70 / 121 / 390 | 8.26 | n/a | n/a | n/a | n/a | 1.30x | 0.106 |
| fragmentation | 1 | scudo | 3337248.48 | 0.38x | 70 / 121 / 131 | 7.48 | n/a | n/a | n/a | n/a | 1.34x | 0.107 |

For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard; other allocators report `null`. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
