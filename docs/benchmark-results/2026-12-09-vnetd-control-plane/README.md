# vNET control-plane API benchmark

This compares the vNET daemon's authenticated `GET /v1/networks` endpoint with the system allocator and Memguard Balanced. It exercises HTTP parsing, token authentication, and a SQLite read through the actual `vnetd` binary. Each process uses a fresh empty database and token. The Linux run is under WSL2; it is not native Linux or dataplane evidence.

Both systems ran five paired repetitions in alternating order. Each repetition measured four concurrent workers issuing 1,000 requests each after one warm-up request. Throughput is total requests divided by elapsed wall time. Latencies are per-request client-side durations. Initial and peak working set were sampled every 5 ms during the workload. All measured requests returned HTTP 200 with valid JSON. Raw JSON records every run, binary hash, profile, Memguard library hash, and platform metadata; per-process logs are retained alongside results.

## Results

| Host | Allocator | Median throughput (req/s) | Median request latency | p95 latency | p99 latency | Median initial RSS | Median peak RSS |
|---|---|---:|---:|---:|---:|---:|---:|
| Windows 11 x64 | System | 5,046 | 0.411 ms | 1.791 ms | 2.706 ms | 8.59 MiB | 8.94 MiB |
| Windows 11 x64 | Memguard Balanced | 2,175 | 1.362 ms | 4.135 ms | 6.815 ms | 17.25 MiB | 19.15 MiB |
| Native Ubuntu 24.04 x64 | System | 5,875 | 0.568 ms | 1.371 ms | 2.006 ms | 7.61 MiB | 7.81 MiB |
| Native Ubuntu 24.04 x64 | Memguard Balanced | 1,967 | 1.940 ms | 3.470 ms | 4.395 ms | 17.99 MiB | 20.74 MiB |
| WSL2 Linux x64 | System | 4,751 | 0.624 ms | 1.734 ms | 3.327 ms | 7.46 MiB | 7.74 MiB |
| WSL2 Linux x64 | Memguard Balanced | 2,082 | 1.700 ms | 3.634 ms | 7.155 ms | 17.69 MiB | 20.53 MiB |

The median of the five within-pair Memguard/system throughput ratios was **0.472 on Windows** (range 0.366–0.647), **0.334 on native Ubuntu** (range 0.316–0.343), and **0.438 under WSL2** (range 0.344–0.500). Median paired initial working-set deltas were **8.70 MiB**, **10.33 MiB**, and **10.24 MiB**, respectively. All three Balanced results show a throughput loss and exceed the 4 MiB initial-RSS target in DESIGN.md §14. Throughput ratio is not itself a direct application-runtime overhead calculation, so this endpoint does not establish a precise runtime-overhead percentage.

The first Windows run published with this report is superseded. It used an older local DLL (SHA-256 `bdab7fcc7a36befd073344a8c0fc7417f55f5a99ea5cce0a8209254622931194`) rather than a library rebuilt from the measured Memguard source. Its raw JSON is retained under [`superseded-stale-windows-library/`](superseded-stale-windows-library/); its 4.4% ratio and 4.3 MiB RSS delta must not be used as current results. The corrected Windows run uses DLL SHA-256 `d50f0c5a785101b806f635330b387e50d39afa86cb33a9445533d0facba743d2`, matching the source revision described below.

## Reproduction details

- Memguard source: `e06ac3df61869cd3f4c3f0259be37fbafcad5c1c` (allocator sources are unchanged from `4e658ab`; this commit also contains the benchmark harness and documentation).
- vNET source: `200caf16b2a347992933782493a7bd72775bf198`.
- Windows: Windows 11 10.0.26200, AMD64, AMD Ryzen Family 25 Model 97, MSVC 19.44.35230, stable Rust MSVC target, Python 3.15.2. Memguard DLL built in CMake Release configuration.
- WSL2: Linux `6.18.58.1-microsoft-standard-WSL2`, x86-64, glibc 2.43, GCC 15.2, Rust 1.93.1, Python 3.14.4. It ran on the same physical AMD host; Python did not expose a processor string under WSL.
- Native Linux: Ubuntu 24.04 x64 GitHub-hosted runner, Linux `7.0.0-1020-azure`, glibc 2.39, GCC 13.3, Rust stable, Python 3.12.3. Benchmark workflow run [48414579658](https://github.com/k18labs/memguard/actions/runs/48414579658); Memguard source `c883e71520fa8022bac6acfe2e293bfe00ab71a8`, vNET source `200caf16b2a347992933782493a7bd72775bf198`.
- The system build disables vNET's optional Memguard feature. The Memguard build enables `vnet-cli/memguard` and initializes `Profile::Balanced`.
- Raw results: [`windows/results.json`](windows/results.json), [`linux-native/results.json`](linux-native/results.json), [`linux-wsl2/results.json`](linux-wsl2/results.json), and the per-process logs in those directories.

## Limits and follow-up

This is one application control-plane path, not a representative end-to-end workload or the Linux dataplane. WSL2 is not native Linux. The empty database and fixed request mix do not model network creation, sustained database growth, or production traffic. Process memory sampling can miss short-lived peaks. The result establishes that this Memguard-enabled vNET Balanced configuration performs materially worse on this request path; it does not establish why or generalize to other applications or profiles.

The application-performance gate remains open. A paired profile-isolation run, linked from [the profile report](../2026-12-09-vnetd-profile-isolation/README.md), shows Performance near system throughput on Windows and WSL2 while Balanced remains substantially slower. The allocator currently sends Performance through a sharded fast path and serializes Balanced allocations; that design difference is a strong optimization lead, not yet a proven sole cause. Preserve Balanced protections while investigating the serialized path. The native Linux run closes the OS-coverage gap for this control-plane endpoint; a representative stateful vNET scenario and performance improvements against the provisional targets are still required. Allocator-wide fragmentation and equivalent-settings allocator comparisons remain separate open gates.
