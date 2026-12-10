# Current-main vNET application comparison

## Scope and source revisions

Workflow [48656457423](https://github.com/k18labs/memguard/actions/runs/48656457423) ran successfully on native hosted Linux x64 and Windows x64. Memguard was built from `540349e1917e5eb7407aa664901e0c5a0a54ad14`; vNET was pinned to `200caf16b2a347992933782493a7bd72775bf198`. Each comparison used five alternating system-allocator/Memguard pairs, four workers, and 1,000 requests per worker. Raw JSON, process logs, binaries' hashes, checksums, and the exact diagnostic patch are retained under [`run-48656457423/`](run-48656457423/).

The populated-state workload creates 16 networks and 48 endpoints, then rotates among authenticated network-list, network-get, and endpoint-list requests. It exercises vNET's HTTP and SQLite control-plane path, not its Linux dataplane, network namespaces, or a broad production workload. Matching operation counts and logical checksums confirm equivalent request traces.

## Balanced profile

| Host | System median req/s | Memguard median req/s | Paired throughput ratio (range) | Memguard p50/p95/p99 latency | Initial working-set delta | Peak working set: system / Memguard |
|---|---:|---:|---:|---:|---:|---:|
| Linux x64 | 6,141.3 | 235.6 | 0.0384 (0.0366–0.0396) | 6.293 / 49.286 / 60.824 ms | +12.61 MiB | 8.34 / 31.57 MiB |
| Windows x64 | 7,870.2 | 218.7 | 0.0281 (0.0272–0.0296) | 8.177 / 60.789 / 72.908 ms | +9.97 MiB | 7.72 / 25.39 MiB |

The Balanced profile misses the provisional throughput and initial-RSS goals by a wide margin on this workload. Windows throughput was especially poor. This result is a regression from the preceding current-main run; it warrants allocator-path investigation before any performance or production-readiness claim.

## Performance-profile diagnostic control

This diagnostic comparison uses a separate vNET patch to select Memguard's Performance profile. It changes multiple protection settings and is not an equivalent-protection comparison or a causal isolation experiment.

| Host | System median req/s | Memguard median req/s | Paired throughput ratio (range) | Memguard p50/p95/p99 latency | Initial working-set delta | Peak working set: system / Memguard |
|---|---:|---:|---:|---:|---:|---:|
| Linux x64 | 6,168.9 | 5,266.2 | 0.8537 (0.8400–0.8624) | 0.634 / 1.441 / 1.821 ms | +9.89 MiB | 8.24 / 18.34 MiB |
| Windows x64 | 7,887.9 | 7,548.8 | 0.9540 (0.9102–0.9686) | 0.459 / 0.943 / 1.167 ms | +8.61 MiB | 7.69 / 16.43 MiB |

The diagnostic profile approaches system throughput, especially on Windows, while remaining well above the provisional +4 MiB initial working-set target. Its patch SHA-256 is recorded in each platform's raw JSON. Because it changes several protection settings, these results do not identify an individual cause or demonstrate equivalent protection.

## Empty-state control

The workflow also ran the prior authenticated `GET /v1/networks` workload with empty state. Median paired throughput ratios were 0.3484 (range 0.3442–0.3540) on Linux and 0.2951 (0.2809–0.3074) on Windows. Initial working-set deltas were +10.43 MiB and +8.70 MiB. This control continues to miss the provisional performance and memory goals.

## Conclusion and limits

The run adds a reproducible native Windows/Linux application-shaped measurement, but vNET is one control-plane workload and is not representative of dataplane behavior or a broad end-user application set. Balanced results are severe and should be investigated. The diagnostic Performance control shows a plausible tuning lead, but it relaxes multiple protections and does not meet the RSS target. The representative-application release gate remains open.
