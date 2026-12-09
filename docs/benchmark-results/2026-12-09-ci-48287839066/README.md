# Native benchmark study: route/config index

Hosted native studies completed on the PR merge revision `e6fb4d5769ea30e9feeb15b18d2e84f5b0185042`, which includes PR head `4a0b430097ffb695e0eb94bddebef5db5c33f118`. The [GitHub Actions run](https://github.com/k18labs/memguard/actions/runs/48287839066) passed the Linux x86-64 and Windows x64 studies. Raw per-scenario JSON, generated summaries, and host/toolchain metadata are committed in the platform directories.

The new `route-index` workload builds a 512-entry route/config index and performs 20,000 deterministic lookup/update requests per worker, with 20% updates. Index construction and request processing are timed together. Each platform ran one and four workers with seven repetitions. Linux compared system malloc, memguard, mimalloc, jemalloc, and Scudo; Windows compared system malloc and memguard. The results are per-host comparisons; Linux and Windows timing values should not be combined.

| Platform | Workers | System malloc requests/s | Memguard requests/s | Memguard/system | System p99 | Memguard p99 | System peak RSS | Memguard peak RSS |
|---|---:|---:|---:|---:|---:|---:|---:|
| Linux x86-64 | 1 | 1.943M | 1.142M | 0.59x | 3.97 µs | 4.12 µs | 4.70 MiB | 12.51 MiB |
| Linux x86-64 | 4 | 5.449M | 1.881M | 0.35x | 2.08 µs | 6.58 µs | 5.55 MiB | 13.75 MiB |
| Windows x64 | 1 | 2.080M | 1.308M | 0.63x | 1.60 µs | 3.10 µs | 3.94 MiB | 11.66 MiB |
| Windows x64 | 4 | 5.789M | 1.763M | 0.30x | 2.10 µs | 6.50 µs | 5.15 MiB | 12.92 MiB |

The test harness validates matching request/update counts and checksums across allocators and repeats, and verifies that memguard has no live allocations after each run. The observed memguard throughput was below system malloc in all four route-index comparisons. The workload is synthetic and application-shaped; it is not an external application benchmark and does not establish the provisional application overhead targets. Peak RSS is the whole worker process during the run, not incremental initial RSS. The provisional 4 MiB incremental initial-RSS goal is therefore not measured here.

All timings are informational and specific to these hosted runners. The Linux host was Ubuntu 24.04.5 with GCC 13.3.0 and an Intel Xeon Platinum 8573C; Windows used Windows Server 2022 with MSVC 19.44 and an Intel x64 runner. See each `metadata.json` for full runner and package details, and `summary.md`/`summary.json` for every workload's medians and repeat dispersion.
