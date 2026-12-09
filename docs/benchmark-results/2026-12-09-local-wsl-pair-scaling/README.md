# Local WSL2 pair-workload scaling baseline — 2026-12-09

This local Release-with-debug-info Linux x86-64 build was run under WSL2 on an AMD Ryzen 7 7800X3D host. Each backend ran in an isolated benchmark worker process with the same pair workload, 200,000 allocation/free pairs per worker, and one measured repeat per process. Three fresh CLI invocations were recorded per backend and worker count. The order was Memguard then system allocator at each worker count; this is a baseline, not a randomized paired experiment.

| Workers | Backend | Median pairs/s | Range across three runs |
|---:|---|---:|---:|
| 1 | Memguard Performance | 9,852,409 | 9,367,499–10,000,827 |
| 1 | system allocator | 83,604,386 | 77,291,191–87,693,759 |
| 4 | Memguard Performance | 10,701,033 | 10,451,114–11,045,081 |
| 4 | system allocator | 322,314,995 | 310,980,568–348,530,877 |

These WSL2 figures are a local diagnostic baseline, not native Linux results or a target-hardware release benchmark. The workload is a synthetic allocate/write/free pair and does not establish application overhead, security coverage, RSS targets, or fragmentation. Use the raw JSON runs to recompute values. A separate Valgrind Callgrind run showed the worker thread spending instruction counts inside both Memguard allocation and deallocation adapters; Callgrind instruction totals are not wall-clock profiles and do not measure lock wait time, so they do not identify a safe synchronization change by themselves.

## Reproduction

The build used GCC 15.2.0, CMake `RelWithDebInfo`, and the existing `memguard benchmark` CLI. Each raw file contains the full host and workload metadata. Runs used:

```text
memguard benchmark --workload pair --allocator memguard --iterations 200000 --threads 1 --repeats 1
memguard benchmark --workload pair --allocator system_malloc --iterations 200000 --threads 1 --repeats 1
```

Repeat at `--threads 4` for the second worker count. Each result is stored in `raw/`.
