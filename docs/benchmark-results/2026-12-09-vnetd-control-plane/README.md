# vNET control-plane API benchmark

This benchmark compares the vNET daemon's authenticated `GET /v1/networks` endpoint with the system allocator and Memguard's Balanced profile. It exercises HTTP parsing, token authentication, and a SQLite read through the actual `vnetd` binary. Each process uses a fresh empty database and token. The Linux run is under WSL2; it is not native Linux or dataplane evidence.

Both systems ran five paired repetitions in alternating order. Each repetition measured four concurrent workers issuing 1,000 requests each after one warm-up request. Throughput is total requests divided by elapsed wall time. Latencies are per-request client-side durations. Initial and peak working set were sampled at process level every 5 ms during the measured workload. The raw JSON records each run, binary SHA-256, and platform metadata; logs are retained alongside each platform's results.

## Results

| Host | Allocator | Median throughput (req/s) | Median request latency | p95 latency | p99 latency | Median initial RSS | Median peak RSS |
|---|---|---:|---:|---:|---:|---:|---:|
| Windows 11 x64 | System | 10,088 | 0.339 ms | 0.691 ms | 0.960 ms | 8.59 MiB | 9.02 MiB |
| Windows 11 x64 | Memguard Balanced | 446 | 8.00 ms | 17.53 ms | 23.51 ms | 12.91 MiB | 14.97 MiB |
| WSL2 Linux x64 | System | 4,751 | 0.624 ms | 1.734 ms | 3.327 ms | 7.46 MiB | 7.74 MiB |
| WSL2 Linux x64 | Memguard Balanced | 2,082 | 1.70 ms | 3.634 ms | 7.155 ms | 17.69 MiB | 20.53 MiB |

Memguard achieved 4.43% of system throughput on Windows and 43.81% under WSL2. Median initial RSS increased by 4.32 MiB and 10.23 MiB, respectively. Both throughput results show a severe loss relative to the provisional Balanced runtime-overhead target of 25% in DESIGN.md §14, though throughput ratio is not itself a direct application-runtime overhead calculation. Both initial RSS deltas also exceed the 4 MiB target. These results are a material performance issue for this integration and do not close the application-performance gate. All measured requests returned HTTP 200 with valid JSON.

## Reproduction details

- Memguard commit: `4e658abf2c9102b0c9b3be202ae5b3314eee301e`.
- vNET source revision: `200caf16b2a347992933782493a7bd72775bf198` (the checkout had local modifications; these measurements include that working tree and are not a clean upstream revision).
- Windows: Windows 11 10.0.26200, AMD64, AMD Ryzen Family 25 Model 97, MSVC Rust target, Python 3.15.2.
- WSL2: Linux `6.18.58.1-microsoft-standard-WSL2`, x86-64, glibc 2.43, GCC 15.2, Rust 1.93.1, Python 3.14.4. It ran on the same physical AMD host; Python did not expose a processor string under WSL.
- The system build disables vNET's optional Memguard feature. The Memguard build enables `vnet-cli/memguard` and initializes `Profile::Balanced`.
- Output: [`windows/results.json`](windows/results.json), [`linux-wsl2/results.json`](linux-wsl2/results.json), and the per-process logs in each platform directory.

## Limits and follow-up

This is one application control-plane path, not a representative end-to-end workload or the Linux dataplane. WSL2 performance is not a substitute for native Linux. The empty database and fixed request mix do not model network creation, sustained database growth, or production traffic. Process memory sampling can miss short-lived peaks. The comparison establishes that this particular Memguard-enabled vNET binary performs materially worse on this request path; it does not establish the source of the slowdown or generalize to other applications, profiles, or protection settings.

The application-performance gate remains open. Investigate allocation hot paths and configuration, then repeat the paired workload on clean native Linux and Windows hosts and add a representative stateful vNET scenario before considering the gate met. Allocator-wide fragmentation and equivalent-settings allocator comparisons remain a separate open gate.
