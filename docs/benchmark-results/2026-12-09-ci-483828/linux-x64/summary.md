# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Profile | Median ops/s | vs system | vs uncached memguard | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | After-run fragmented MiB | Staged fragmented MiB | Staged largest range MiB | Payload slack bytes | Max/min | CV |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | n/a | 53596326.94 | 1.00x | n/a | 40 / 71 / 87 | 5.12 | n/a | n/a | n/a | n/a | n/a | 1.35x | 0.123 |
| pair | 1 | memguard | performance | 6431015.40 | 0.12x | n/a | 182 / 205 / 262 | 11.36 | 1.38 | 0.00 | n/a | n/a | n/a | 1.06x | 0.019 |
| pair | 1 | memguard_thread_cache | performance | 6465554.93 | 0.12x | 1.01x | 177 / 200 / 244 | 11.37 | 1.38 | 0.00 | n/a | n/a | n/a | 1.02x | 0.009 |
| pair | 1 | memguard_balanced | balanced | 668542.76 | 0.01x | n/a | 617 / 6697 / 8413 | 20.24 | 29.44 | 0.04 | n/a | n/a | n/a | 1.02x | 0.005 |
| pair | 1 | mimalloc | n/a | 52418195.51 | 0.98x | n/a | 45 / 68 / 83 | 5.12 | n/a | n/a | n/a | n/a | n/a | 1.15x | 0.041 |
| pair | 1 | jemalloc | n/a | 18480226.80 | 0.34x | n/a | 52 / 71 / 87 | 5.92 | n/a | n/a | n/a | n/a | n/a | 1.14x | 0.037 |
| pair | 1 | scudo | n/a | 26841371.79 | 0.50x | n/a | 63 / 100 / 117 | 5.30 | n/a | n/a | n/a | n/a | n/a | 1.64x | 0.135 |
| pair | 4 | system_malloc | n/a | 90178959.02 | 1.00x | n/a | 53 / 91 / 124 | 5.11 | n/a | n/a | n/a | n/a | n/a | 1.66x | 0.202 |
| pair | 4 | memguard | performance | 4561493.17 | 0.05x | n/a | 830 / 1767 / 2648 | 11.61 | 5.50 | 3.00 | n/a | n/a | n/a | 1.09x | 0.031 |
| pair | 4 | memguard_thread_cache | performance | 3982116.20 | 0.04x | 0.87x | 646 / 2837 / 6369 | 11.57 | 5.44 | 3.00 | n/a | n/a | n/a | 1.42x | 0.120 |
| pair | 4 | memguard_balanced | balanced | 241294.70 | 0.00x | n/a | 2911 / 126100 / 243386 | 24.57 | 29.56 | 0.23 | n/a | n/a | n/a | 1.01x | 0.003 |
| pair | 4 | mimalloc | n/a | 101356337.84 | 1.12x | n/a | 61 / 92 / 160 | 5.36 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.060 |
| pair | 4 | jemalloc | n/a | 34505242.06 | 0.38x | n/a | 73 / 501 / 1610 | 7.55 | n/a | n/a | n/a | n/a | n/a | 1.52x | 0.141 |
| pair | 4 | scudo | n/a | 45526290.75 | 0.50x | n/a | 92 / 123 / 204 | 5.43 | n/a | n/a | n/a | n/a | n/a | 1.12x | 0.039 |
| churn | 1 | system_malloc | n/a | 33819499.92 | 1.00x | n/a | 51 / 86 / 118 | 5.01 | n/a | n/a | n/a | n/a | n/a | 1.37x | 0.119 |
| churn | 1 | memguard | performance | 6340060.96 | 0.19x | n/a | 186 / 268 / 304 | 11.59 | 1.38 | 0.00 | n/a | n/a | n/a | 1.44x | 0.146 |
| churn | 1 | memguard_thread_cache | performance | 6408906.23 | 0.19x | 1.01x | 180 / 206 / 243 | 11.51 | 1.38 | 0.00 | n/a | n/a | n/a | 1.00x | 0.001 |
| churn | 1 | memguard_balanced | balanced | 515762.42 | 0.02x | n/a | 621 / 9715 / 11570 | 20.36 | 29.44 | 0.04 | n/a | n/a | n/a | 1.01x | 0.005 |
| churn | 1 | mimalloc | n/a | 33521186.06 | 0.99x | n/a | 58 / 95 / 128 | 5.01 | n/a | n/a | n/a | n/a | n/a | 1.47x | 0.146 |
| churn | 1 | jemalloc | n/a | 14352411.99 | 0.42x | n/a | 67 / 75 / 115 | 5.68 | n/a | n/a | n/a | n/a | n/a | 1.50x | 0.155 |
| churn | 1 | scudo | n/a | 18993583.21 | 0.56x | n/a | 88 / 103 / 134 | 5.40 | n/a | n/a | n/a | n/a | n/a | 1.18x | 0.052 |
| churn | 4 | system_malloc | n/a | 66476886.24 | 1.00x | n/a | 54 / 94 / 143 | 5.01 | n/a | n/a | n/a | n/a | n/a | 1.95x | 0.307 |
| churn | 4 | memguard | performance | 4592285.13 | 0.07x | n/a | 603 / 1168 / 1808 | 11.80 | 5.50 | 3.00 | n/a | n/a | n/a | 1.19x | 0.054 |
| churn | 4 | memguard_thread_cache | performance | 4204604.24 | 0.06x | 0.92x | 557 / 2019 / 5019 | 11.77 | 5.50 | 3.00 | n/a | n/a | n/a | 1.19x | 0.057 |
| churn | 4 | memguard_balanced | balanced | 264625.55 | 0.00x | n/a | 2980 / 109551 / 237250 | 24.95 | 29.67 | 0.50 | n/a | n/a | n/a | 1.02x | 0.006 |
| churn | 4 | mimalloc | n/a | 69937375.45 | 1.05x | n/a | 65 / 98 / 171 | 5.34 | n/a | n/a | n/a | n/a | n/a | 1.56x | 0.136 |
| churn | 4 | jemalloc | n/a | 28190431.86 | 0.42x | n/a | 74 / 345 / 519 | 7.07 | n/a | n/a | n/a | n/a | n/a | 1.40x | 0.094 |
| churn | 4 | scudo | n/a | 27164330.79 | 0.41x | n/a | 90 / 123 / 191 | 5.46 | n/a | n/a | n/a | n/a | n/a | 1.39x | 0.122 |
| request-cache | 1 | system_malloc | n/a | 3335619.79 | 1.00x | n/a | 250 / 663 / 718 | 5.14 | n/a | n/a | n/a | n/a | n/a | 1.06x | 0.018 |
| request-cache | 1 | memguard | performance | 1782781.23 | 0.53x | n/a | 447 / 1015 / 1070 | 11.84 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.002 |
| request-cache | 1 | memguard_thread_cache | performance | 1772275.12 | 0.53x | 0.99x | 460 / 972 / 1114 | 11.86 | 1.25 | 0.00 | n/a | n/a | n/a | 1.01x | 0.002 |
| request-cache | 1 | memguard_balanced | balanced | 145582.81 | 0.04x | n/a | 5593 / 16653 / 20821 | 14.22 | 3.74 | 0.00 | n/a | n/a | n/a | 1.00x | 0.001 |
| request-cache | 1 | mimalloc | n/a | 3277016.71 | 0.98x | n/a | 273 / 693 / 811 | 5.21 | n/a | n/a | n/a | n/a | n/a | 1.24x | 0.087 |
| request-cache | 1 | jemalloc | n/a | 3253461.50 | 0.98x | n/a | 258 / 671 / 736 | 5.67 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.011 |
| request-cache | 1 | scudo | n/a | 2901410.09 | 0.87x | n/a | 304 / 724 / 862 | 5.38 | n/a | n/a | n/a | n/a | n/a | 1.32x | 0.086 |
| request-cache | 4 | system_malloc | n/a | 9158547.04 | 1.00x | n/a | 558 / 804 / 854 | 5.02 | n/a | n/a | n/a | n/a | n/a | 1.54x | 0.160 |
| request-cache | 4 | memguard | performance | 2197188.53 | 0.24x | n/a | 1873 / 3288 / 4609 | 12.24 | 5.00 | 3.00 | n/a | n/a | n/a | 1.13x | 0.038 |
| request-cache | 4 | memguard_thread_cache | performance | 2167122.93 | 0.24x | 0.99x | 1929 / 3331 / 4957 | 12.23 | 5.00 | 3.00 | n/a | n/a | n/a | 1.15x | 0.053 |
| request-cache | 4 | memguard_balanced | balanced | 92224.24 | 0.01x | n/a | 15250 / 269987 / 556286 | 14.50 | 4.76 | 0.00 | n/a | n/a | n/a | 1.01x | 0.003 |
| request-cache | 4 | mimalloc | n/a | 7161925.77 | 0.78x | n/a | 574 / 832 / 937 | 5.16 | n/a | n/a | n/a | n/a | n/a | 1.12x | 0.036 |
| request-cache | 4 | jemalloc | n/a | 7718954.71 | 0.84x | n/a | 571 / 822 / 889 | 6.09 | n/a | n/a | n/a | n/a | n/a | 1.44x | 0.116 |
| request-cache | 4 | scudo | n/a | 5584839.82 | 0.61x | n/a | 653 / 923 / 1061 | 6.32 | n/a | n/a | n/a | n/a | n/a | 1.27x | 0.082 |
| route-index | 1 | system_malloc | n/a | 2545498.88 | 1.00x | n/a | 865 / 1272 / 2529 | 5.06 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.012 |
| route-index | 1 | memguard | performance | 1619919.17 | 0.64x | n/a | 1075 / 2091 / 2999 | 12.84 | 1.81 | 0.00 | n/a | n/a | n/a | 1.05x | 0.016 |
| route-index | 1 | memguard_thread_cache | performance | 1612339.56 | 0.63x | 1.00x | 1108 / 2094 / 3171 | 12.86 | 1.81 | 0.00 | n/a | n/a | n/a | 1.01x | 0.004 |
| route-index | 1 | memguard_balanced | balanced | 166009.07 | 0.07x | n/a | 7904 / 12754 / 17458 | 14.96 | 4.33 | 0.00 | n/a | n/a | n/a | 1.01x | 0.002 |
| route-index | 1 | mimalloc | n/a | 2548305.68 | 1.00x | n/a | 875 / 1285 / 2393 | 5.37 | n/a | n/a | n/a | n/a | n/a | 1.13x | 0.038 |
| route-index | 1 | jemalloc | n/a | 2554507.77 | 1.00x | n/a | 862 / 1254 / 1883 | 5.76 | n/a | n/a | n/a | n/a | n/a | 1.04x | 0.013 |
| route-index | 1 | scudo | n/a | 2362346.93 | 0.93x | n/a | 910 / 1363 / 2384 | 5.73 | n/a | n/a | n/a | n/a | n/a | 1.20x | 0.057 |
| route-index | 4 | system_malloc | n/a | 6300777.37 | 1.00x | n/a | 313 / 1250 / 1531 | 5.84 | n/a | n/a | n/a | n/a | n/a | 1.54x | 0.157 |
| route-index | 4 | memguard | performance | 2200731.77 | 0.35x | n/a | 663 / 2727 / 4942 | 14.05 | 6.38 | 3.00 | n/a | n/a | n/a | 1.29x | 0.093 |
| route-index | 4 | memguard_thread_cache | performance | 2511407.36 | 0.40x | 1.14x | 636 / 2775 / 4932 | 14.11 | 6.38 | 3.00 | n/a | n/a | n/a | 1.14x | 0.040 |
| route-index | 4 | memguard_balanced | balanced | 62587.47 | 0.01x | n/a | 11079 / 224671 / 889467 | 27.39 | 8.89 | 0.00 | n/a | n/a | n/a | 1.03x | 0.009 |
| route-index | 4 | mimalloc | n/a | 6045877.48 | 0.96x | n/a | 313 / 1258 / 1549 | 6.38 | n/a | n/a | n/a | n/a | n/a | 1.22x | 0.073 |
| route-index | 4 | jemalloc | n/a | 5668988.07 | 0.90x | n/a | 317 / 1255 / 1539 | 6.88 | n/a | n/a | n/a | n/a | n/a | 1.61x | 0.176 |
| route-index | 4 | scudo | n/a | 4894062.81 | 0.78x | n/a | 344 / 1356 / 1931 | 6.83 | n/a | n/a | n/a | n/a | n/a | 1.17x | 0.051 |
| fragmentation | 1 | system_malloc | n/a | 15935658.19 | 1.00x | n/a | 63 / 83 / 88 | 6.23 | n/a | n/a | n/a | n/a | 4096 | 1.24x | 0.065 |
| fragmentation | 1 | memguard | performance | 5005835.55 | 0.31x | n/a | 151 / 175 / 258 | 13.98 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.10x | 0.031 |
| fragmentation | 1 | memguard_thread_cache | performance | 4973361.43 | 0.31x | 0.99x | 154 / 180 / 244 | 14.01 | 5.00 | 4.00 | 2.49 | 0.03 | 3986 | 1.12x | 0.039 |
| fragmentation | 1 | memguard_balanced | balanced | 174585.31 | 0.01x | n/a | 6007 / 8819 / 11686 | 47.36 | 55.22 | 3.66 | 0.23 | 0.00 | 0 | 1.05x | 0.021 |
| fragmentation | 1 | mimalloc | n/a | 11212597.58 | 0.70x | n/a | 56 / 74 / 84 | 8.87 | n/a | n/a | n/a | n/a | 625664 | 1.13x | 0.042 |
| fragmentation | 1 | jemalloc | n/a | 9145616.51 | 0.57x | n/a | 51 / 76 / 297 | 8.50 | n/a | n/a | n/a | n/a | 291840 | 1.05x | 0.018 |
| fragmentation | 1 | scudo | n/a | 6499431.95 | 0.41x | n/a | 66 / 105 / 116 | 7.89 | n/a | n/a | n/a | n/a | n/a | 1.96x | 0.175 |
| sqlite | 1 | system_malloc | n/a | 298998.31 | 1.00x | n/a | 3621 / 4308 / 5700 | 5.78 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.004 |
| sqlite | 1 | memguard | performance | 213499.04 | 0.71x | n/a | 4912 / 5632 / 8241 | 13.26 | 1.69 | 0.00 | n/a | n/a | n/a | 1.02x | 0.006 |
| sqlite | 1 | memguard_thread_cache | performance | 208876.29 | 0.70x | 0.98x | 5018 / 5728 / 8571 | 13.27 | 1.69 | 0.00 | n/a | n/a | n/a | 1.00x | 0.002 |
| sqlite | 1 | memguard_balanced | balanced | 19366.14 | 0.06x | n/a | 53156 / 67363 / 103181 | 28.38 | 17.21 | 0.15 | n/a | n/a | n/a | 1.02x | 0.005 |
| sqlite | 1 | mimalloc | n/a | 295016.44 | 0.99x | n/a | 3585 / 5597 / 7703 | 7.85 | n/a | n/a | n/a | n/a | n/a | 1.36x | 0.114 |
| sqlite | 1 | jemalloc | n/a | 312969.16 | 1.05x | n/a | 3470 / 4178 / 5196 | 6.69 | n/a | n/a | n/a | n/a | n/a | 1.01x | 0.003 |
| sqlite | 1 | scudo | n/a | 233502.22 | 0.78x | n/a | 4174 / 6558 / 11266 | 8.82 | n/a | n/a | n/a | n/a | n/a | 1.23x | 0.082 |

`protection_profile` in raw results identifies the memguard profile used. `memguard` and `memguard_thread_cache` use Performance; `memguard_balanced` uses Balanced with the same disabled diagnostic collection. Platform and optional allocator backends have no equivalent protection profile. For `fragmentation`, staged span counters are sampled while alternating allocations remain live. The after-run counters are sampled after cleanup. These allocator-internal values are available only for memguard and memguard_thread_cache and memguard_balanced; other allocators report `null`. The payload-capacity slack sample is measured after the timed run over 512 varied requests and reports usable payload bytes minus requested bytes. Usable payload excludes allocator metadata, redzones, and inaccessible guard pages; allocations with redzones expose only their requested bytes as usable. This is request-size-class slack, not allocator-wide fragmentation or reserved-space overhead. A backend reports `n/a` when its native usable-size query is unavailable. The `vs uncached memguard` column compares the cached backend with the uncached Performance profile under the same workload. Process peak RSS is reported separately and is not an allocator fragmentation measure.
Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
