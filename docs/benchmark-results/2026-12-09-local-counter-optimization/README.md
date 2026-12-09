# Allocation-counter optimization before/after pilot

This same-host pilot compares the exact parent revision `a7676261fd67569c5ae1f9e8f78bb85f1a406f0c` with the adjacent optimization commit `4e1559e334dd1c867a7a33952b2f5a1f06f1a60e` (`perf: remove metadata locks from allocation counters`). The optimization replaces metadata-statistics lookups in allocation admission/peak accounting with tracked live-byte counters. The commit changes only `src/alloc/allocator.cpp`.

Both revisions were built with the optimized CMake benchmark preset and Clang 23.1.4 (llvm-mingw). The same Windows 11 host ran seven repeats for each workload and worker count, alternating which revision ran first in each repeat. Pair and churn used 200,000 iterations per worker; request-cache used 50,000 requests per worker. Every command measured `system_malloc` and `memguard`. Timed rates below are the median Memguard operations per second.

| Workload | Workers | Before | After | Median change |
|---|---:|---:|---:|---:|
| Pair | 1 | 1,201,972 | 1,213,908 | +1.0% |
| Pair | 4 | 721,519 | 736,850 | +2.1% |
| Churn | 1 | 1,026,823 | 1,058,619 | +3.1% |
| Churn | 4 | 672,783 | 680,291 | +1.1% |
| Request-cache | 1 | 1,175,461 | 1,204,210 | +2.4% |
| Request-cache | 4 | 1,050,570 | 1,088,233 | +3.6% |

The observed Memguard median changes were small and within the repeat ranges. The system-malloc medians moved from -27.0% to +33.6% depending on workload and worker count, showing substantial host timing variation. These results do not establish a measurable benefit from the counter change; they are evidence from one Windows host, not a cross-platform performance claim.

The raw output from every one-repeat command and the aggregate summary are included in [`raw/`](raw/) and [`summary.json`](summary.json). Validation confirmed identical workload settings and repeat coverage for both revisions; request-cache counts and checksums matched across revisions and allocators. The optimization remains open for better controlled hosted or multi-host before/after measurement.

## Host and toolchain

- OS: Windows 11, build 26200
- CPU: AMD64 Family 25 Model 97 Stepping 2, AuthenticAMD
- Logical processors: 8
- Compiler: Clang 23.1.4 (llvm-mingw)
- CMake: 4.4.4
- Repeats: 7 per workload/worker/revision
- Worker counts: 1 and 4