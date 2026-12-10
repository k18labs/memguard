# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Staged process RSS Δ (MiB) | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| churn | 1 | system_malloc | n/a | 24237509.17 | 1.00x | n/a | 60 / 90 / 91 | 4.99 | n/a | n/a | n/a | n/a | n/a | n/a | 1.83x | 0.292 |
| churn | 1 | memguard | performance | 5757804.68 | 0.24x | n/a | 191 / 330 / 371 | 11.47 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.31x | 0.083 |
| churn | 1 | memguard_thread_cache | performance | 5861788.41 | 0.24x | 1.02x | 190 / 211 / 320 | 11.42 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| churn | 1 | memguard_balanced | balanced | 287120.12 | 0.01x | n/a | 932 / 21631 / 26870 | 20.24 | n/a | 29.44 | 0.04 | n/a | n/a | n/a | 1.01x | 0.003 |
| churn | 1 | mimalloc | n/a | 21349878.07 | 0.88x | n/a | 61 / 100 / 140 | 4.99 | n/a | n/a | n/a | n/a | n/a | n/a | 1.30x | 0.108 |
| churn | 1 | jemalloc | n/a | 8932185.37 | 0.37x | n/a | 80 / 91 / 110 | 5.65 | n/a | n/a | n/a | n/a | n/a | n/a | 1.73x | 0.228 |
| churn | 1 | scudo | n/a | 10765725.70 | 0.44x | n/a | 120 / 130 / 141 | 5.28 | n/a | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.058 |
| churn | 4 | system_malloc | n/a | 45237024.76 | 1.00x | n/a | 70 / 100 / 120 | 4.98 | n/a | n/a | n/a | n/a | n/a | n/a | 1.95x | 0.327 |
| churn | 4 | memguard | performance | 5942035.84 | 0.13x | n/a | 440 / 811 / 1533 | 11.60 | n/a | 5.50 | 3.00 | n/a | n/a | n/a | 1.50x | 0.131 |
| churn | 4 | memguard_thread_cache | performance | 4613042.41 | 0.10x | 0.78x | 420 / 1764 / 2896 | 11.62 | n/a | 5.50 | 3.00 | n/a | n/a | n/a | 1.42x | 0.114 |
| churn | 4 | memguard_balanced | balanced | 147260.84 | 0.00x | n/a | 2084 / 192570 / 776362 | 24.70 | n/a | 29.71 | 0.56 | n/a | n/a | n/a | 1.02x | 0.007 |
| churn | 4 | mimalloc | n/a | 41819532.30 | 0.92x | n/a | 70 / 101 / 130 | 5.26 | n/a | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.012 |
| churn | 4 | jemalloc | n/a | 20764710.29 | 0.46x | n/a | 90 / 471 / 621 | 7.08 | n/a | n/a | n/a | n/a | n/a | n/a | 2.09x | 0.256 |
| churn | 4 | scudo | n/a | 21857415.28 | 0.48x | n/a | 120 / 140 / 180 | 5.29 | n/a | n/a | n/a | n/a | n/a | n/a | 1.26x | 0.086 |
| fragmentation | 1 | system_malloc | n/a | 9395922.08 | 1.00x | n/a | 60 / 100 / 111 | 6.09 | 2.09 | n/a | n/a | n/a | n/a | 4096 | 1.13x | 0.045 |
| fragmentation | 1 | memguard | performance | 3419271.60 | 0.36x | n/a | 201 / 230 / 391 | 13.82 | 2.99 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.21x | 0.062 |
| fragmentation | 1 | memguard_thread_cache | performance | 3498079.47 | 0.37x | 1.02x | 201 / 221 / 380 | 13.83 | 2.98 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.14x | 0.040 |
| fragmentation | 1 | memguard_balanced | balanced | 70974.79 | 0.01x | n/a | 15760 / 20548 / 31499 | 47.21 | 3.14 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.06x | 0.018 |
| fragmentation | 1 | mimalloc | n/a | 5965414.32 | 0.63x | n/a | 80 / 91 / 140 | 8.80 | 3.84 | n/a | n/a | n/a | n/a | 625664 | 1.25x | 0.076 |
| fragmentation | 1 | jemalloc | n/a | 5712939.09 | 0.61x | n/a | 60 / 100 / 391 | 8.38 | 3.34 | n/a | n/a | n/a | n/a | 291840 | 1.10x | 0.038 |
| fragmentation | 1 | scudo | n/a | 3231381.11 | 0.34x | n/a | 70 / 121 / 140 | 7.89 | 2.25 | n/a | n/a | n/a | n/a | n/a | 1.41x | 0.111 |
| pair | 1 | system_malloc | n/a | 42662625.66 | 1.00x | n/a | 40 / 60 / 90 | 4.90 | n/a | n/a | n/a | n/a | n/a | n/a | 1.19x | 0.056 |
| pair | 1 | memguard | performance | 5788583.67 | 0.14x | n/a | 191 / 210 / 240 | 11.26 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.008 |
| pair | 1 | memguard_thread_cache | performance | 5976628.45 | 0.14x | 1.03x | 191 / 210 / 241 | 11.24 | n/a | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.005 |
| pair | 1 | memguard_balanced | balanced | 325633.03 | 0.01x | n/a | 922 / 19136 / 24295 | 20.11 | n/a | 29.44 | 0.04 | n/a | n/a | n/a | 1.03x | 0.010 |
| pair | 1 | mimalloc | n/a | 32159909.36 | 0.75x | n/a | 51 / 90 / 110 | 4.90 | n/a | n/a | n/a | n/a | n/a | n/a | 1.51x | 0.143 |
| pair | 1 | jemalloc | n/a | 12186638.12 | 0.29x | n/a | 50 / 90 / 101 | 5.74 | n/a | n/a | n/a | n/a | n/a | n/a | 1.22x | 0.059 |
| pair | 1 | scudo | n/a | 16581266.24 | 0.39x | n/a | 70 / 121 / 160 | 5.23 | n/a | n/a | n/a | n/a | n/a | n/a | 1.61x | 0.132 |
| pair | 4 | system_malloc | n/a | 78154132.26 | 1.00x | n/a | 60 / 100 / 120 | 5.02 | n/a | n/a | n/a | n/a | n/a | n/a | 1.52x | 0.162 |
| pair | 4 | memguard | performance | 8508470.90 | 0.11x | n/a | 440 / 931 / 2063 | 11.52 | n/a | 5.50 | 3.00 | n/a | n/a | n/a | 1.16x | 0.048 |
| pair | 4 | memguard_thread_cache | performance | 6143241.17 | 0.08x | 0.72x | 411 / 2104 / 4007 | 11.49 | n/a | 5.44 | 3.00 | n/a | n/a | n/a | 2.56x | 0.262 |
| pair | 4 | memguard_balanced | balanced | 144950.96 | 0.00x | n/a | 2384 / 292847 / 620146 | 24.50 | n/a | 29.48 | 0.28 | n/a | n/a | n/a | 1.02x | 0.007 |
| pair | 4 | mimalloc | n/a | 57419932.93 | 0.73x | n/a | 61 / 100 / 121 | 5.37 | n/a | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.071 |
| pair | 4 | jemalloc | n/a | 21447087.54 | 0.27x | n/a | 80 / 711 / 2434 | 7.42 | n/a | n/a | n/a | n/a | n/a | n/a | 1.53x | 0.151 |
| pair | 4 | scudo | n/a | 27712426.49 | 0.35x | n/a | 120 / 141 / 200 | 5.31 | n/a | n/a | n/a | n/a | n/a | n/a | 1.15x | 0.049 |
| request-cache | 1 | system_malloc | n/a | 2542283.77 | 1.00x | n/a | 310 / 831 / 922 | 5.10 | n/a | n/a | n/a | n/a | n/a | n/a | 1.07x | 0.025 |
| request-cache | 1 | memguard | performance | 1494071.79 | 0.59x | n/a | 531 / 1202 / 1273 | 11.75 | n/a | 1.25 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| request-cache | 1 | memguard_thread_cache | performance | 1458418.12 | 0.57x | 0.98x | 551 / 1182 / 1343 | 11.73 | n/a | 1.25 | 0.00 | n/a | n/a | n/a | 1.05x | 0.015 |
| request-cache | 1 | memguard_balanced | balanced | 130857.46 | 0.05x | n/a | 5440 / 18755 / 26269 | 14.13 | n/a | 3.74 | 0.00 | n/a | n/a | n/a | 1.02x | 0.008 |
| request-cache | 1 | mimalloc | n/a | 2426617.51 | 0.95x | n/a | 330 / 852 / 1072 | 5.10 | n/a | n/a | n/a | n/a | n/a | n/a | 1.09x | 0.032 |
| request-cache | 1 | jemalloc | n/a | 2531689.15 | 1.00x | n/a | 320 / 841 / 932 | 5.54 | n/a | n/a | n/a | n/a | n/a | n/a | 1.07x | 0.026 |
| request-cache | 1 | scudo | n/a | 2091578.77 | 0.82x | n/a | 400 / 942 / 1202 | 6.41 | n/a | n/a | n/a | n/a | n/a | n/a | 1.34x | 0.090 |
| request-cache | 4 | system_malloc | n/a | 7586145.71 | 1.00x | n/a | 761 / 1092 / 1153 | 4.90 | n/a | n/a | n/a | n/a | n/a | n/a | 1.56x | 0.166 |
| request-cache | 4 | memguard | performance | 3020496.03 | 0.40x | n/a | 1503 / 2374 / 3366 | 12.10 | n/a | 5.00 | 3.00 | n/a | n/a | n/a | 1.08x | 0.024 |
| request-cache | 4 | memguard_thread_cache | performance | 2971000.20 | 0.39x | 0.98x | 1553 / 2284 / 3226 | 12.18 | n/a | 5.00 | 3.00 | n/a | n/a | n/a | 1.10x | 0.033 |
| request-cache | 4 | memguard_balanced | balanced | 65726.00 | 0.01x | n/a | 22531 / 333272 / 751062 | 14.45 | n/a | 4.75 | 0.00 | n/a | n/a | n/a | 1.03x | 0.009 |
| request-cache | 4 | mimalloc | n/a | 4982657.61 | 0.66x | n/a | 761 / 1102 / 1223 | 5.08 | n/a | n/a | n/a | n/a | n/a | n/a | 1.13x | 0.038 |
| request-cache | 4 | jemalloc | n/a | 4966001.14 | 0.65x | n/a | 791 / 1122 / 1202 | 5.90 | n/a | n/a | n/a | n/a | n/a | n/a | 1.53x | 0.164 |
| request-cache | 4 | scudo | n/a | 4115777.56 | 0.54x | n/a | 851 / 1222 / 1423 | 7.46 | n/a | n/a | n/a | n/a | n/a | n/a | 2.44x | 0.226 |
| route-index | 1 | system_malloc | n/a | 1971638.18 | 1.00x | n/a | 1072 / 1572 / 4890 | 4.95 | n/a | n/a | n/a | n/a | n/a | n/a | 1.07x | 0.026 |
| route-index | 1 | memguard | performance | 1280067.42 | 0.65x | n/a | 1322 / 2344 / 4207 | 12.82 | n/a | 1.81 | 0.00 | n/a | n/a | n/a | 1.03x | 0.011 |
| route-index | 1 | memguard_thread_cache | performance | 1285080.86 | 0.65x | 1.00x | 1363 / 2355 / 4378 | 12.72 | n/a | 1.81 | 0.00 | n/a | n/a | n/a | 1.05x | 0.016 |
| route-index | 1 | memguard_balanced | balanced | 151693.96 | 0.08x | n/a | 7935 / 19185 / 27341 | 14.88 | n/a | 4.33 | 0.00 | n/a | n/a | n/a | 1.04x | 0.011 |
| route-index | 1 | mimalloc | n/a | 1887786.75 | 0.96x | n/a | 1152 / 1743 / 5149 | 5.19 | n/a | n/a | n/a | n/a | n/a | n/a | 1.16x | 0.059 |
| route-index | 1 | jemalloc | n/a | 1919294.99 | 0.97x | n/a | 1102 / 1623 / 3717 | 5.63 | n/a | n/a | n/a | n/a | n/a | n/a | 1.10x | 0.034 |
| route-index | 1 | scudo | n/a | 1677230.42 | 0.85x | n/a | 1182 / 1833 / 4589 | 5.63 | n/a | n/a | n/a | n/a | n/a | n/a | 1.32x | 0.083 |
| route-index | 4 | system_malloc | n/a | 5152540.31 | 1.00x | n/a | 381 / 1543 / 1914 | 5.61 | n/a | n/a | n/a | n/a | n/a | n/a | 1.50x | 0.136 |
| route-index | 4 | memguard | performance | 2750181.14 | 0.53x | n/a | 611 / 2404 / 4468 | 14.06 | n/a | 6.38 | 3.00 | n/a | n/a | n/a | 1.18x | 0.054 |
| route-index | 4 | memguard_thread_cache | performance | 2737329.18 | 0.53x | 1.00x | 601 / 2364 / 4418 | 14.04 | n/a | 6.38 | 3.00 | n/a | n/a | n/a | 1.02x | 0.005 |
| route-index | 4 | memguard_balanced | balanced | 37598.44 | 0.01x | n/a | 15208 / 244837 / 2181403 | 27.32 | n/a | 8.39 | 0.00 | n/a | n/a | n/a | 1.02x | 0.009 |
| route-index | 4 | mimalloc | n/a | 4445312.27 | 0.86x | n/a | 390 / 1523 / 1844 | 6.30 | n/a | n/a | n/a | n/a | n/a | n/a | 1.13x | 0.040 |
| route-index | 4 | jemalloc | n/a | 4293782.30 | 0.83x | n/a | 391 / 1573 / 1884 | 6.88 | n/a | n/a | n/a | n/a | n/a | n/a | 1.80x | 0.206 |
| route-index | 4 | scudo | n/a | 3760782.63 | 0.73x | n/a | 430 / 1653 / 2014 | 6.67 | n/a | n/a | n/a | n/a | n/a | n/a | 1.10x | 0.030 |
| sqlite | 1 | system_malloc | n/a | 209179.76 | 1.00x | n/a | 5230 / 6182 / 9919 | 5.71 | n/a | n/a | n/a | n/a | n/a | n/a | 1.05x | 0.016 |
| sqlite | 1 | memguard | performance | 157380.57 | 0.75x | n/a | 6572 / 7574 / 15278 | 13.20 | n/a | 1.69 | 0.00 | n/a | n/a | n/a | 1.04x | 0.013 |
| sqlite | 1 | memguard_thread_cache | performance | 152931.37 | 0.73x | 0.97x | 6752 / 8757 / 15229 | 13.25 | n/a | 1.69 | 0.00 | n/a | n/a | n/a | 1.09x | 0.034 |
| sqlite | 1 | memguard_balanced | balanced | 6358.33 | 0.03x | n/a | 165178 / 205543 / 245318 | 28.34 | n/a | 17.21 | 0.15 | n/a | n/a | n/a | 1.02x | 0.007 |
| sqlite | 1 | mimalloc | n/a | 195783.45 | 0.94x | n/a | 5089 / 9949 / 15498 | 8.62 | n/a | n/a | n/a | n/a | n/a | n/a | 1.43x | 0.118 |
| sqlite | 1 | jemalloc | n/a | 216195.43 | 1.03x | n/a | 5040 / 5980 / 8105 | 6.63 | n/a | n/a | n/a | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | scudo | n/a | 150044.29 | 0.72x | n/a | 5771 / 11491 / 25137 | 8.76 | n/a | n/a | n/a | n/a | n/a | n/a | 1.32x | 0.095 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.

Staged process RSS delta is whole-process resident memory after 512 varied allocations are staged and half are released, minus the resident baseline before staging. It includes runtime, library, allocator metadata, and resident pages; it is not an allocator-internal fragmentation counter.