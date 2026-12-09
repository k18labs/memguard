# Native Linux allocator benchmark study

Repeated timings are informational. Dispersion is shown for each backend and is not a pass/fail threshold.
All scenarios used the same iteration count and deterministic workload for every allocator.

| Workload | Workers | Allocator | Median ops/s | vs system | p50/p95/p99 ns | Peak RSS MiB | Reserved MiB | Fragmented MiB | Max/min | CV |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 52497778.69 | 1.00x | 40 / 50 / 71 | 4.69 | n/a | n/a | 1.64x | 0.141 |
| pair | 1 | memguard | 1049820.39 | 0.02x | 170 / 270 / 360 | 10.40 | 1.38 | 0.00 | 1.05x | 0.016 |
| pair | 1 | mimalloc | 33014408.64 | 0.63x | 50 / 70 / 90 | 4.69 | n/a | n/a | 1.39x | 0.137 |
| pair | 1 | jemalloc | 16356202.77 | 0.31x | 40 / 61 / 71 | 5.72 | n/a | n/a | 1.27x | 0.084 |
| pair | 1 | scudo | 22353996.55 | 0.43x | 60 / 100 / 111 | 5.12 | n/a | n/a | 1.77x | 0.215 |
| pair | 4 | system_malloc | 92149390.29 | 1.00x | 50 / 81 / 110 | 4.60 | n/a | n/a | 1.57x | 0.188 |
| pair | 4 | memguard | 607509.89 | 0.01x | 290 / 22548 / 211102 | 11.02 | 2.50 | 0.00 | 1.03x | 0.008 |
| pair | 4 | mimalloc | 75136539.53 | 0.82x | 51 / 80 / 100 | 5.15 | n/a | n/a | 1.51x | 0.116 |
| pair | 4 | jemalloc | 25935685.79 | 0.28x | 70 / 571 / 1923 | 7.35 | n/a | n/a | 1.56x | 0.161 |
| pair | 4 | scudo | 31717281.04 | 0.34x | 100 / 130 / 150 | 5.20 | n/a | n/a | 1.27x | 0.082 |
| churn | 1 | system_malloc | 33879952.49 | 1.00x | 50 / 80 / 80 | 4.69 | n/a | n/a | 1.75x | 0.248 |
| churn | 1 | memguard | 919530.27 | 0.03x | 191 / 290 / 381 | 10.51 | 1.38 | 0.00 | 1.08x | 0.027 |
| churn | 1 | mimalloc | 28442870.86 | 0.84x | 50 / 80 / 91 | 4.69 | n/a | n/a | 1.38x | 0.115 |
| churn | 1 | jemalloc | 12053026.33 | 0.36x | 60 / 71 / 80 | 5.60 | n/a | n/a | 1.66x | 0.184 |
| churn | 1 | scudo | 13214995.69 | 0.39x | 90 / 110 / 121 | 5.13 | n/a | n/a | 1.59x | 0.172 |
| churn | 4 | system_malloc | 54604754.07 | 1.00x | 60 / 90 / 101 | 4.66 | n/a | n/a | 1.94x | 0.279 |
| churn | 4 | memguard | 620410.35 | 0.01x | 320 / 29824 / 144968 | 11.46 | 2.50 | 0.00 | 1.07x | 0.024 |
| churn | 4 | mimalloc | 50614632.46 | 0.93x | 60 / 90 / 101 | 5.16 | n/a | n/a | 1.17x | 0.051 |
| churn | 4 | jemalloc | 23906550.25 | 0.44x | 70 / 370 / 521 | 7.00 | n/a | n/a | 2.00x | 0.294 |
| churn | 4 | scudo | 25551082.55 | 0.47x | 100 / 130 / 150 | 5.23 | n/a | n/a | 1.34x | 0.100 |
| request-cache | 1 | system_malloc | 2856487.01 | 1.00x | 271 / 761 / 821 | 4.69 | n/a | n/a | 1.06x | 0.022 |
| request-cache | 1 | memguard | 1746117.94 | 0.61x | 431 / 1021 / 1122 | 10.78 | 1.25 | 0.00 | 1.03x | 0.009 |
| request-cache | 1 | mimalloc | 2269496.54 | 0.79x | 330 / 851 / 991 | 4.75 | n/a | n/a | 1.29x | 0.114 |
| request-cache | 1 | jemalloc | 2767413.35 | 0.97x | 280 / 761 / 822 | 5.48 | n/a | n/a | 1.04x | 0.016 |
| request-cache | 1 | scudo | 2400855.59 | 0.84x | 331 / 831 / 1012 | 5.21 | n/a | n/a | 1.13x | 0.039 |
| request-cache | 4 | system_malloc | 8654750.95 | 1.00x | 671 / 962 / 1022 | 4.65 | n/a | n/a | 1.58x | 0.140 |
| request-cache | 4 | memguard | 2693908.80 | 0.31x | 1332 / 3085 / 6480 | 11.19 | 2.00 | 0.00 | 1.49x | 0.139 |
| request-cache | 4 | mimalloc | 5735873.90 | 0.66x | 661 / 971 / 1061 | 4.90 | n/a | n/a | 1.16x | 0.044 |
| request-cache | 4 | jemalloc | 6260191.00 | 0.72x | 661 / 971 / 1051 | 5.81 | n/a | n/a | 1.57x | 0.152 |
| request-cache | 4 | scudo | 4769213.24 | 0.55x | 751 / 1081 / 1202 | 5.59 | n/a | n/a | 1.24x | 0.070 |

Raw per-scenario benchmark JSON is in `raw/`. Host, compiler, package and allocator metadata is in `metadata.json`.
These measurements do not establish DESIGN.md performance targets or general allocator rankings.
