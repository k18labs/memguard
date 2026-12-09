# Hosted Performance and Balanced profile comparison

The [hosted CI run](https://github.com/k18labs/memguard/actions/runs/48315388086) compared Memguard Performance (`memguard`) with Balanced (`memguard_balanced`) on the same workloads and hosts. It also measured the Performance thread-cache variant. Every allocator and scenario used seven repeats. The PR head was `0ecea620b992ba1abbe9c8bff8fa168adc012e18`; the runner checked out merge revision `784812a47d43d2798e9bdbec3886dd0e13762c2c`, recorded in both host metadata files.

Balanced used its sampled guard-page, redzone, and quarantine settings, with diagnostic event collection and stack tracing disabled. Performance disabled guards, redzones, quarantine, diagnostics, and stack tracing. Platform allocators are baselines without equivalent protection.

Ratios below divide median throughput for Balanced by median throughput for Performance on the same host, workload, and worker count. They describe these harness workloads; they are not application-wide overhead measurements and do not establish the provisional DESIGN.md targets. Timing values have no pass/fail thresholds.

| Platform | Workload | Workers | Balanced / Performance | Balanced / system malloc | Balanced p50 / p95 / p99 ns | Balanced peak RSS MiB |
|---|---|---:|---:|---:|---:|---:|
| Linux x64 | churn | 1 | 0.086x | 0.015x | 684 / 9940 / 12157 | 20.14 |
| Linux x64 | churn | 4 | 0.066x | 0.004x | 2948 / 95575 / 217823 | 24.94 |
| Linux x64 | fragmentation | 1 | 0.031x | 0.01x | 7055 / 10876 / 16945 | 45.27 |
| Linux x64 | pair | 1 | 0.108x | 0.014x | 681 / 6861 / 8637 | 20.11 |
| Linux x64 | pair | 4 | 0.053x | 0.002x | 3535 / 140948 / 260158 | 24.29 |
| Linux x64 | request-cache | 1 | 0.081x | 0.042x | 5800 / 16897 / 21740 | 14.07 |
| Linux x64 | request-cache | 4 | 0.043x | 0.01x | 19810 / 313487 / 578119 | 14.37 |
| Linux x64 | route-index | 1 | 0.101x | 0.062x | 8273 / 13483 / 18118 | 14.8 |
| Linux x64 | route-index | 4 | 0.025x | 0.008x | 14639 / 342236 / 1158931 | 27.24 |
| Linux x64 | sqlite | 1 | 0.084x | 0.059x | 59191 / 75362 / 119795 | 28.27 |
| Windows x64 | churn | 1 | 0.05x | 0.022x | 1600 / 15800 / 16500 | 16.08 |
| Windows x64 | churn | 4 | 0.019x | 0.009x | 9100 / 298900 / 599500 | 20.14 |
| Windows x64 | fragmentation | 1 | 0.032x | 0.017x | 11200 / 12900 / 18600 | 16.57 |
| Windows x64 | pair | 1 | 0.072x | 0.042x | 1300 / 7900 / 8600 | 16.07 |
| Windows x64 | pair | 4 | 0.02x | 0.014x | 4000 / 286700 / 597000 | 19.95 |
| Windows x64 | request-cache | 1 | 0.101x | 0.069x | 6000 / 15200 / 20500 | 11.86 |
| Windows x64 | request-cache | 4 | 0.021x | 0.009x | 51300 / 343400 / 576000 | 12.01 |
| Windows x64 | route-index | 1 | 0.132x | 0.09x | 8400 / 13300 / 16000 | 12.77 |
| Windows x64 | route-index | 4 | 0.013x | 0.006x | 30700 / 347300 / 727000 | 20.77 |

Balanced throughput was lower than Performance across these measurements, while peak RSS rose substantially for some scenarios. The workload mix, profile settings, hardware, and allocator build all affect these results; use the raw data for context rather than treating the ratios as a general performance guarantee.

Detailed summaries, raw JSON, and recorded host metadata are in [`linux-x64/`](linux-x64/) and [`windows-x64/`](windows-x64/).
