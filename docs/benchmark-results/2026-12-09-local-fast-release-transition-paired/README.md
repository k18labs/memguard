# Fast-release metadata transition study — 2026-12-09

This same-host Windows study compares parent revision `6cc2ed3b3fe548f1716687f4603871b51fdc3749` with candidate `b193c242ab0c56eff841345ead6311baf3dedc01`. The candidate combines the Performance-profile metadata transition from allocated directly to reusable after returning a block under its owning shard lock. It retains generation/owner checks, double-free history, and active/reusable accounting.

Both revisions were built with the optimized CMake benchmark preset, Clang 23.1.4 (llvm-mingw), and the same Windows 11 host. Each workload/worker combination ran seven one-repeat comparisons. Baseline and candidate order alternated by repeat. Every command selected `system_malloc` and `memguard`, with 100,000 operations or requests per worker. The table reports the median of the seven Memguard rates. Request-cache checksums matched between allocators and revisions; pair runs completed with identical configured operation counts.

| Workload | Workers | Parent Memguard ops/s | Candidate Memguard ops/s | Change |
|---|---:|---:|---:|---:|
| Pair | 1 | 7,440,255 | 7,770,853 | +4.4% |
| Pair | 4 | 5,618,948 | 6,026,729 | +7.3% |
| Request-cache | 1 | 2,494,108 | 2,614,051 | +4.8% |
| Request-cache | 4 | 4,596,470 | 5,020,799 | +9.2% |

These are directional results from one machine. System allocator rates differed substantially between some paired revision runs, and the observed Memguard changes are modest; this study does not establish a universal gain, representative application overhead, or the provisional performance targets. The raw one-repeat JSON results for all 56 invocations and the calculated medians are in [`raw/`](raw/) and [`summary.json`](summary.json). Request-cache checksums match across allocators and revisions; pair runs completed with identical configured operation counts.

## Host and toolchain

- OS: Windows 11, build 26200
- CPU: AMD Ryzen 7 7800X3D 8-Core Processor
- Logical processors: 8
- Compiler: Clang 23.1.4 (llvm-mingw)
- Build: CMake benchmark preset, Release
- Repeats: 7 per workload/worker/revision, alternating revision order
- Workloads: pair and request-cache; 1 and 4 workers
