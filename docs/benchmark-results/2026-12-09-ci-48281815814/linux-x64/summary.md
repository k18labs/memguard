# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 38989942.15 | 1.00x | 39 / 86 / 110 | 4.69 | n/a | n/a | 1.52x | 0.146 |
| pair | 1 | memguard | 4122655.94 | 0.11x | 262 / 292 / 356 | 20.86 | 1.38 | 0.00 | 1.02x | 0.006 |
| pair | 1 | mimalloc | 31055910.27 | 0.80x | 56 / 84 / 125 | 4.69 | n/a | n/a | 1.39x | 0.144 |
| pair | 1 | jemalloc | 13453147.97 | 0.35x | 53 / 80 / 111 | 5.69 | n/a | n/a | 1.38x | 0.096 |
| pair | 1 | scudo | 18508808.25 | 0.47x | 78 / 130 / 162 | 5.06 | n/a | n/a | 1.46x | 0.165 |
| pair | 4 | system_malloc | 80817803.43 | 1.00x | 60 / 113 / 157 | 4.64 | n/a | n/a | 1.61x | 0.166 |
| pair | 4 | memguard | 3384850.49 | 0.04x | 1009 / 2815 / 8139 | 21.03 | 5.50 | 3.00 | 1.25x | 0.074 |
| pair | 4 | mimalloc | 81241401.11 | 1.01x | 63 / 105 / 156 | 5.15 | n/a | n/a | 1.38x | 0.109 |
| pair | 4 | jemalloc | 22794660.09 | 0.28x | 79 / 799 / 2403 | 7.30 | n/a | n/a | 1.51x | 0.137 |
| pair | 4 | scudo | 33965855.40 | 0.42x | 106 / 152 / 198 | 5.19 | n/a | n/a | 1.13x | 0.041 |
| churn | 1 | system_malloc | 24872574.69 | 1.00x | 57 / 103 / 111 | 4.65 | n/a | n/a | 1.59x | 0.207 |
| churn | 1 | memguard | 4104844.96 | 0.17x | 266 / 302 / 370 | 21.00 | 1.38 | 0.00 | 1.02x | 0.007 |
| churn | 1 | mimalloc | 30669201.99 | 1.23x | 61 / 100 / 147 | 4.65 | n/a | n/a | 1.23x | 0.078 |
| churn | 1 | jemalloc | 9021290.56 | 0.36x | 73 / 94 / 121 | 5.60 | n/a | n/a | 1.97x | 0.287 |
| churn | 1 | scudo | 13052902.17 | 0.52x | 110 / 129 / 167 | 5.06 | n/a | n/a | 1.38x | 0.115 |
| churn | 4 | system_malloc | 48545766.07 | 1.00x | 62 / 118 / 166 | 4.65 | n/a | n/a | 2.04x | 0.296 |
| churn | 4 | memguard | 3343563.89 | 0.07x | 794 / 1957 / 3141 | 21.11 | 5.50 | 3.00 | 1.11x | 0.032 |
| churn | 4 | mimalloc | 50220357.51 | 1.03x | 72 / 122 / 170 | 5.12 | n/a | n/a | 1.29x | 0.091 |
| churn | 4 | jemalloc | 19038151.65 | 0.39x | 79 / 522 / 680 | 6.94 | n/a | n/a | 1.41x | 0.137 |
| churn | 4 | scudo | 21479208.09 | 0.44x | 107 / 147 / 196 | 5.19 | n/a | n/a | 1.66x | 0.161 |
| request-cache | 1 | system_malloc | 2691987.14 | 1.00x | 299 / 820 / 883 | 4.69 | n/a | n/a | 1.07x | 0.025 |
| request-cache | 1 | memguard | 1344059.39 | 0.50x | 570 / 1306 / 1388 | 21.25 | 1.25 | 0.00 | 1.05x | 0.016 |
| request-cache | 1 | mimalloc | 2457531.88 | 0.91x | 333 / 864 / 1042 | 4.69 | n/a | n/a | 1.14x | 0.053 |
| request-cache | 1 | jemalloc | 2544516.44 | 0.95x | 305 / 829 / 908 | 5.48 | n/a | n/a | 1.05x | 0.021 |
| request-cache | 1 | scudo | 2184284.88 | 0.81x | 394 / 944 / 1149 | 5.17 | n/a | n/a | 1.34x | 0.112 |
| request-cache | 4 | system_malloc | 7671706.50 | 1.00x | 734 / 1047 / 1119 | 4.69 | n/a | n/a | 1.13x | 0.047 |
| request-cache | 4 | memguard | 1629606.44 | 0.21x | 2360 / 4469 / 9469 | 21.77 | 5.00 | 3.00 | 1.28x | 0.078 |
| request-cache | 4 | mimalloc | 5386423.65 | 0.70x | 724 / 1063 / 1175 | 4.90 | n/a | n/a | 1.16x | 0.050 |
| request-cache | 4 | jemalloc | 5814729.35 | 0.76x | 727 / 1061 / 1151 | 5.72 | n/a | n/a | 1.55x | 0.142 |
| request-cache | 4 | scudo | 4693132.93 | 0.61x | 834 / 1190 / 1399 | 5.35 | n/a | n/a | 1.35x | 0.096 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
