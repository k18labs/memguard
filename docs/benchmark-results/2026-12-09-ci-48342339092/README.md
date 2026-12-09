# Native allocator studies — 2026-12-09

Both native manual studies ran from `main` at `fcf2be4258997f365890faf641f8095f90a43d67` in Release mode. Linux run [48342339092](https://github.com/k18labs/memguard/actions/runs/48342339092) completed on Ubuntu 24.04 x86-64 with seven repeats and seven available backends, including mimalloc, jemalloc, and Scudo. Windows run [48342346022](https://github.com/k18labs/memguard/actions/runs/48342346022) completed on Windows Server 2022 x64 with seven repeats and the platform allocator plus Memguard profiles. Raw samples, summaries, and host/toolchain metadata are retained in the platform directories.

## Representative results

| Workload | Platform | Workers | Performance profile vs platform allocator | Balanced profile vs platform allocator |
|---|---|---:|---:|---:|
| Pair | Linux | 1 | 0.12x | 0.013x |
| Pair | Linux | 4 | 0.042x | 0.0024x |
| Request cache | Linux | 1 | 0.52x | 0.042x |
| Request cache | Linux | 4 | 0.24x | 0.011x |
| Route index | Linux | 1 | 0.62x | 0.063x |
| Route index | Linux | 4 | 0.38x | 0.010x |
| SQLite CRUD/index | Linux | 1 | 0.70x | 0.060x |
| Pair | Windows | 1 | 0.57x | 0.042x |
| Pair | Windows | 4 | 0.76x | 0.015x |
| Request cache | Windows | 1 | 0.70x | 0.072x |
| Request cache | Windows | 4 | 0.42x | 0.009x |
| Route index | Windows | 1 | 0.70x | 0.093x |
| Route index | Windows | 4 | 0.46x | 0.0064x |

Ratios are median operations per second relative to system malloc for the same host and workload; higher is faster. These are isolated allocator and library workloads. Route index is an in-process synthetic harness, and SQLite exercises a real database library through its custom allocator interface but is not a complete application. The studies do not demonstrate the provisional <=10% Performance or <=25% Balanced application-overhead targets. Peak RSS and repeat dispersion are in each platform summary. Several RSS figures include the same worker/runtime harness and must not be treated as incremental application RSS.

## Platform data

- [Linux x86-64 summary](linux-x64/summary.md), [metadata](linux-x64/metadata.json), [raw runs](linux-x64/raw/)
- [Windows x64 summary](windows-x64/summary.md), [metadata](windows-x64/metadata.json), [raw runs](windows-x64/raw/)
