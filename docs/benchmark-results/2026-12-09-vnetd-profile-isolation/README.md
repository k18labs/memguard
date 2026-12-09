# vNET profile isolation benchmark

This follow-up reruns the vNET `GET /v1/networks` control-plane workload with the native Memguard library rebuilt from the current repository source, then changes only the vNET runtime profile from Balanced to Performance for a diagnostic comparison. The Performance variant was built from an isolated worktree and was not merged into vNET. The system binary and request mix remain the same. Each run uses five paired repetitions, four workers, and 1,000 requests per worker.

## Paired results

The throughput column is the median of each pair's Memguard/system requests-per-second ratio; the range shows the five paired ratios. RSS is the median within-pair difference in initial working set.

| Host | Profile | Paired throughput ratio (range) | Memguard p50 / p95 / p99 | Initial working-set delta |
|---|---|---:|---:|---:|
| Windows 11 x64 | Balanced | 0.472 (0.366–0.647) | 1.362 / 4.135 / 6.815 ms | +8.70 MiB |
| Windows 11 x64 | Performance | 1.089 (0.662–1.415) | 0.391 / 1.504 / 2.931 ms | +8.31 MiB |
| WSL2 Linux x64 | Balanced | 0.438 (0.344–0.500) | 1.700 / 3.634 / 7.155 ms | +10.24 MiB |
| WSL2 Linux x64 | Performance | 0.918 (0.873–1.169) | 0.712 / 2.072 / 3.235 ms | +9.58 MiB |

Balanced loses about 53–56% of system throughput on this path. Performance is near system throughput across both environments. This points to Balanced allocation handling as the main performance lead. The source shows `try_allocate_fast` currently accepts only `Profile::performance`; other profiles fall through to `AllocatorState::mutex` in the top-level allocate/deallocate path. That is a strong correlation, not a demonstrated complete cause. The profile switch also changes guard sampling, redzones, quarantine, and diagnostics, so this test does not isolate any one of those costs.

The initial-working-set increase persists under both profiles and misses the 4 MiB target. It needs a separate investigation of runtime state and process memory. Performance here is a diagnostic control only; switching vNET's default to Performance would reduce its configured protections and is not proposed by this study.

## Build and raw evidence

- Memguard source revision: `e06ac3df61869cd3f4c3f0259be37fbafcad5c1c`. The allocator code is unchanged from `4e658ab`; this revision adds the benchmark harness and evidence documentation.
- vNET source revision: `200caf16b2a347992933782493a7bd72775bf198`; the Performance-only profile edit was isolated to a temporary worktree and not committed.
- Current Windows DLL SHA-256: `d50f0c5a785101b806f635330b387e50d39afa86cb33a9445533d0facba743d2`.
- Current Linux shared-library SHA-256: `5d9dd6138e06fa8bec931dda073fb7452f41d2d8ec68cab029d6fee4b2e9e27d`.
- Windows builds used MSVC 19.44.35230 / Rust MSVC Release. WSL2 builds used GCC 15.2 / Rust 1.93.1 Release on the same physical Windows 11 AMD host.
- Raw Performance-profile runs: [`windows/results.json`](windows/results.json) and [`linux-wsl2/results.json`](linux-wsl2/results.json), with per-process logs in the same directories.
- Balanced raw runs are in the [control-plane report](../2026-12-09-vnetd-control-plane/README.md). Its superseded first Windows run and this study's superseded first Windows Performance run used an older DLL and are retained in their `superseded-stale-windows-library` directories for audit only.

## Interpretation limits

This remains one HTTP/SQLite control-plane path, with an empty database and fixed request mix. WSL2 is not native Linux, and the five-repeat ranges show host/run variability. It is evidence to prioritize a protected allocation path that preserves Balanced safeguards while reducing serialization; it does not prove that a particular allocator change will meet the target. Native Linux and stateful application workloads are still required before closing the release gate.
