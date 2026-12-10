# vNET stateful Performance-profile diagnostic

## Scope

This is a diagnostic control for the five-pair native stateful vNET daemon API workload. It runs the same 16-network, 48-endpoint read trace used by the [Balanced comparison](../2026-12-10-vnetd-stateful/README.md): 4 workers, 4,000 requests per process, alternating paired order, and identical checksums. The vNET source is pinned to `200caf16b2a347992933782493a7bd72775bf198`; Memguard is `c32643167f08b3a5be27728a7cb962d0318efe5b`. The only vNET source change is the one-line `Profile::Balanced` to `Profile::Performance` edit in `crates/cli/src/memguard_runtime.rs`, recorded in [`benchmarks/vnet/profile-performance-diagnostic.patch`](../../../../benchmarks/vnet/profile-performance-diagnostic.patch). Exact generated patch copies and hashes are in each platform directory.

Workflow: [run 48633565636](https://github.com/k18labs/memguard/actions/runs/48633565636). Both native jobs and artifact uploads succeeded. The measurements use hosted GitHub runners; absolute results should be compared within each paired run, not across different hosts.

## Results

| Host | Paired throughput ratio (range) | Memguard p50 / p95 / p99 | Initial working-set delta | Peak working-set delta |
|---|---:|---:|---:|---:|
| Linux x64 | 0.912 (0.898–0.921) | 1.034 / 1.991 / 2.523 ms | +9.89 MiB | +10.18 MiB |
| Windows x64 | 0.968 (0.950–0.980) | 1.034 / 1.899 / 2.389 ms | +8.60 MiB | +8.62 MiB |

All ten process runs per platform returned the same logical checksum, `73f46d1690bd52a12b4a1ab161f51b9f0794531a96d4d306ed517e94076954d1`, and recorded 1,336 network-list, 1,332 network-get, and 1,332 endpoint-list operations. Full paired JSON and per-process logs are preserved in [`linux/`](linux/) and [`windows/`](windows/).

For context, the [Balanced stateful run](../2026-12-10-vnetd-stateful/README.md) measured throughput ratios of 0.040 on Linux and 0.035 on Windows, with initial working-set deltas of +12.71 MiB and +10.01 MiB. This diagnostic is consistent with allocator profile or synchronization behavior being a major throughput lead. It does not isolate a single cause: the Performance profile also changes guard sampling, redzones, quarantine, and diagnostics, so it does not prove which mechanism accounts for the difference. It also continues to exceed the provisional +4 MiB initial-memory objective. Performance is used only as a diagnostic control and does not change vNET's Balanced default.

This remains control-plane evidence, not dataplane or broad application coverage. It does not close the representative application-performance gate or the allocator-wide fragmentation comparison.

## Fresh current-main rerun

The diagnostic was repeated on current Memguard `bb3634c22ba7ff17e44c7219e26b1da7a5412cca` and the same vNET revision in [workflow 48644891474](https://github.com/k18labs/memguard/actions/runs/48644891474). The exact per-platform patch and sanitized raw results are in [Linux](linux/current-main-48644891474.json) and [Windows](windows/current-main-48644891474.json).

| Host | Paired ratio (range) | System / diagnostic median req/s | Diagnostic p50 / p95 / p99 | Initial working-set delta | Peak working-set delta |
|---|---:|---:|---:|---:|---:|---:|
| Linux x64 | 0.922 (0.900–0.928) | 3,705.4 / 3,404.2 | 1.037 / 2.028 / 2.597 ms | +9.79 MiB | +9.97 MiB |
| Windows x64 | 0.963 (0.941–0.974) | 3,606.1 / 3,495.0 | 1.035 / 1.894 / 2.379 ms | +8.60 MiB | +8.63 MiB |

The diagnostic remains close to system throughput but misses the provisional memory target. It changes several protection settings at once, so it does not isolate a causal mechanism or close the representative-application gate.

## Reproduction and integrity

The workflow builds system, Balanced, and diagnostic Performance vNET daemons from the pinned revision and a native Memguard library. It applies the tracked patch in `.github/workflows/vnetd-application-benchmark.yml`, records the resulting diff, hashes binaries and the native library, and saves raw process logs without absolute paths or runtime secrets. Patch hashes differ by platform because the generated patch includes Git's platform-specific line endings; each exact applied patch is preserved with that platform's raw JSON.

- Linux patch SHA-256: `d62e1c6b91c3369f58587b4025be89dae60567d87d9c66760054495c2dc3b47a`
- Windows patch SHA-256: `3363ba57234076ca86b3e4ae53496bee5ebac6698ee60774a39ede546bbae48d`
- Memguard commit: `c32643167f08b3a5be27728a7cb962d0318efe5b`
- vNET base commit: `200caf16b2a347992933782493a7bd72775bf198`
- Workflow artifacts are retained by GitHub for 90 days.
