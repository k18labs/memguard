# Local performance-sharding comparison

This informational pilot compares the allocator at `810337a` (before the allocator fast path) with `d80e1d9` on the same Windows 11 host. Both builds used the optimized CMake benchmark preset, Clang 23.1.4 from llvm-mingw, two allocators (`system_malloc` and `memguard`), seven repeats, and the repository's deterministic pair, churn, and request-cache workloads at one and four workers. Full raw results and generated summaries are in `before/` and `after/`.

| Workload | Workers | Memguard before (ops/s) | Memguard after (ops/s) | Change |
|---|---:|---:|---:|---:|
| Pair | 1 | 1,106,312 | 1,717,584 | +55% |
| Pair | 4 | 737,856 | 869,476 | +18% |
| Churn | 1 | 1,050,415 | 1,427,940 | +36% |
| Churn | 4 | 776,832 | 917,160 | +18% |
| Request cache | 1 | 1,120,812 | 2,448,496 | +118% |
| Request cache | 4 | 1,020,910 | 5,040,132 | +394% |

In this run, peak RSS increased from about 11.5 MiB to 13.2–13.4 MiB for memguard. At four workers, reserved allocator memory increased from about 1.4 MiB to 2.0–2.5 MiB, consistent with the additional independent slab pools. The measurements cover these microbenchmarks only; they do not establish the DESIGN.md overhead or initial-RSS goals, application performance, or results on other hardware. Timing spread and background host activity limit the precision of the percentage changes. Hosted Linux and Windows studies are being run separately on the PR.

## Host

- OS: Windows 11, build 26200
- CPU identifier: AMD64 Family 25 Model 97 Stepping 2
- Logical processors: 8
- Compiler: Clang 23.1.4 (llvm-mingw)
- Iterations: 200,000 for pair and churn; 50,000 for request cache
- Repeats: 7
- Worker counts: 1 and 4

The baseline build is commit `810337a`; the sharded build is commit `d80e1d9`.
