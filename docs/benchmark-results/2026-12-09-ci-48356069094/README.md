# Native allocator studies — 2026-12-09 (merged fast-transition change)

Linux run [48356069094](https://github.com/k18labs/memguard/actions/runs/48356069094) and Windows run [48356070547](https://github.com/k18labs/memguard/actions/runs/48356070547) completed successfully from merged `main` at `609854cebb23e8c9e7161676f1f43a70329eda62`, in Release mode. Linux ran on Ubuntu 24.04 x86-64 and included mimalloc, jemalloc, Scudo, and SQLite. Windows ran on Windows Server 2022 x64 and compared the platform allocator with Memguard profiles. Each summary records repeated timings and dispersion; raw samples and host/toolchain metadata are retained in the platform directories.

## Representative results

| Workload | Platform | Workers | Performance vs system allocator | Balanced vs system allocator |
|---|---|---:|---:|---:|
| Pair | Linux | 1 | 0.12x | 0.014x |
| Pair | Linux | 4 | 0.05x | 0.003x |
| SQLite CRUD/index | Linux | 1 | 0.71x | 0.064x |

These are isolated allocator and library workloads, not complete application benchmarks. Balanced-profile ratios are much lower in these scenarios. Measurements do not establish the provisional runtime-overhead or RSS targets. These post-merge runs are not a controlled before/after comparison with the earlier commit: runner hardware and image versions can vary. They show current behavior and should guide future profiling, not support a causal speedup claim.

## Platform data

- [Linux x86-64 summary](linux-x64/summary.md), [metadata](linux-x64/metadata.json), [raw runs](linux-x64/raw/)
- [Windows x64 summary](windows-x64/summary.md), [metadata](windows-x64/metadata.json), [raw runs](windows-x64/raw/)
