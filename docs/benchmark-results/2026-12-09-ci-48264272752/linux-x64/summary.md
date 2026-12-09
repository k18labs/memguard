# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 36861575.94 | 1.00x | 40 / 89 / 115 | 4.65 | n/a | n/a | 1.43x | 0.115 |
| pair | 1 | memguard | 1151427.82 | 0.03x | 229 / 352 / 399 | 8.64 | 1.38 | 0.00 | 1.14x | 0.041 |
| pair | 1 | mimalloc | 36306252.68 | 0.98x | 57 / 88 / 134 | 4.65 | n/a | n/a | 1.46x | 0.141 |
| pair | 1 | jemalloc | 13064279.72 | 0.35x | 54 / 81 / 120 | 5.73 | n/a | n/a | 1.14x | 0.041 |
| pair | 1 | scudo | 17857563.79 | 0.48x | 77 / 131 / 166 | 5.03 | n/a | n/a | 1.39x | 0.106 |
| pair | 4 | system_malloc | 66381833.28 | 1.00x | 61 / 117 / 164 | 4.65 | n/a | n/a | 1.70x | 0.220 |
| pair | 4 | memguard | 543211.30 | 0.01x | 455 / 80831 / 184716 | 9.21 | 1.38 | 0.00 | 1.04x | 0.013 |
| pair | 4 | mimalloc | 74067510.87 | 1.12x | 64 / 106 / 160 | 5.14 | n/a | n/a | 1.26x | 0.072 |
| pair | 4 | jemalloc | 21208345.48 | 0.32x | 81 / 795 / 2724 | 7.35 | n/a | n/a | 1.54x | 0.146 |
| pair | 4 | scudo | 30662447.62 | 0.46x | 107 / 158 / 202 | 5.26 | n/a | n/a | 1.17x | 0.054 |
| churn | 1 | system_malloc | 23875300.26 | 1.00x | 59 / 107 / 120 | 4.71 | n/a | n/a | 1.54x | 0.207 |
| churn | 1 | memguard | 1008845.40 | 0.04x | 224 / 350 / 412 | 8.74 | 1.38 | 0.00 | 1.11x | 0.033 |
| churn | 1 | mimalloc | 27285676.81 | 1.14x | 62 / 92 / 136 | 4.71 | n/a | n/a | 1.28x | 0.090 |
| churn | 1 | jemalloc | 8796024.76 | 0.37x | 76 / 94 / 133 | 5.60 | n/a | n/a | 1.92x | 0.278 |
| churn | 1 | scudo | 12922727.45 | 0.54x | 110 / 126 / 174 | 5.09 | n/a | n/a | 1.49x | 0.140 |
| churn | 4 | system_malloc | 47142923.73 | 1.00x | 64 / 122 / 166 | 4.66 | n/a | n/a | 1.99x | 0.297 |
| churn | 4 | memguard | 520070.81 | 0.01x | 591 / 59328 / 129057 | 9.58 | 1.38 | 0.00 | 1.09x | 0.030 |
| churn | 4 | mimalloc | 52954139.33 | 1.12x | 73 / 116 / 165 | 5.12 | n/a | n/a | 1.25x | 0.066 |
| churn | 4 | jemalloc | 17557872.45 | 0.37x | 82 / 546 / 676 | 6.98 | n/a | n/a | 1.64x | 0.177 |
| churn | 4 | scudo | 23622370.66 | 0.50x | 109 / 162 / 221 | 5.16 | n/a | n/a | 1.56x | 0.155 |
| request-cache | 1 | system_malloc | 2619074.25 | 1.00x | 303 / 839 / 903 | 4.69 | n/a | n/a | 1.04x | 0.013 |
| request-cache | 1 | memguard | 1483582.81 | 0.57x | 508 / 1209 / 1300 | 9.06 | 1.25 | 0.00 | 1.04x | 0.013 |
| request-cache | 1 | mimalloc | 2375054.10 | 0.91x | 352 / 906 / 1079 | 4.69 | n/a | n/a | 1.25x | 0.081 |
| request-cache | 1 | jemalloc | 2536153.89 | 0.97x | 309 / 845 / 915 | 5.48 | n/a | n/a | 1.04x | 0.013 |
| request-cache | 1 | scudo | 1754048.26 | 0.67x | 443 / 1061 / 1286 | 5.12 | n/a | n/a | 1.36x | 0.124 |
| request-cache | 4 | system_malloc | 7689533.55 | 1.00x | 762 / 1095 / 1193 | 4.68 | n/a | n/a | 1.53x | 0.156 |
| request-cache | 4 | memguard | 462603.42 | 0.06x | 5879 / 32961 / 49050 | 9.48 | 1.25 | 0.00 | 1.07x | 0.026 |
| request-cache | 4 | mimalloc | 5186207.00 | 0.67x | 759 / 1109 / 1253 | 4.77 | n/a | n/a | 1.12x | 0.036 |
| request-cache | 4 | jemalloc | 5661861.89 | 0.74x | 762 / 1103 / 1233 | 5.76 | n/a | n/a | 1.54x | 0.133 |
| request-cache | 4 | scudo | 4398539.43 | 0.57x | 857 / 1232 / 1572 | 5.25 | n/a | n/a | 1.16x | 0.045 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
