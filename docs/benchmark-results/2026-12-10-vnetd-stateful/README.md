# vNET authenticated stateful control-plane reads

## Scope

This native Linux x64 study measures authenticated vNET daemon HTTP/SQLite reads over deterministic persisted state: 16 networks and 48 endpoints, with a rotating mix of network-list, network-get, and endpoint-list requests. System allocation is paired against the Memguard Balanced profile. Each process serves 4,000 requests from four workers; five pairs use alternating execution order. The stateful and empty-state workloads are recorded separately. This is control-plane work only; it does not exercise vNET's Linux dataplane or network namespaces.

Workflow: [run 48629820206](https://github.com/k18labs/memguard/actions/runs/48629820206). Sources: Memguard `26261883d813ea24ffd04c2d9fe7b569414edbe6`; vNET `200caf16b2a347992933782493a7bd72775bf198`. Raw per-process results, hashes, operation counts, checksums, and daemon logs are in [`linux/`](linux/).

## Linux results

| Metric | System allocator median | Memguard Balanced median | Difference / ratio |
|---|---:|---:|---:|
| Throughput | 6,294.5 req/s | 253.6 req/s | paired ratio 0.0402 (range 0.0402–0.0411) |
| Request latency p50 | 0.493 ms | 6.142 ms | |
| Request latency p95 | 1.351 ms | 45.969 ms | |
| Request latency p99 | 1.970 ms | 55.145 ms | |
| Initial working set | 7.73 MiB | 20.41 MiB | +12.71 MiB |
| Peak working set | 8.28 MiB | 31.53 MiB | |

Every run processed the same logical read trace and produced checksum `73f46d1690bd52a12b4a1ab161f51b9f0794531a96d4d306ed517e94076954d1`. The recorded operation counts per process were 1,336 network-list, 1,332 network-get, and 1,332 endpoint-list requests.

The result misses the provisional application goals in DESIGN.md §14 by a wide margin. A throughput ratio is not itself a direct runtime-overhead percentage. These results identify a performance issue for follow-up; they do not establish which Memguard subsystem causes it or qualify as a representative production application workload. The configured sample has small persisted state and does not capture every vNET workload.

## Windows results

The native Windows x64 run completed in the same workflow and source revisions. Raw results, binary and DLL hashes, checksums, operation counts, and process logs are in [`windows/`](windows/).

| Metric | System allocator median | Memguard Balanced median | Difference / ratio |
|---|---:|---:|---:|
| Throughput | 4,064.4 req/s | 143.7 req/s | paired ratio 0.0352 (range 0.0351–0.0356) |
| Request latency p50 | 0.816 ms | 12.668 ms | |
| Request latency p95 | 1.813 ms | 88.585 ms | |
| Request latency p99 | 2.377 ms | 101.224 ms | |
| Initial working set | 6.99 MiB | 17.00 MiB | +10.01 MiB |
| Peak working set | 7.66 MiB | 25.12 MiB | |

All ten processes returned the same checksum and operation counts as the Linux run. The measured DLL SHA-256 was `f0e9984b4861d4244fe3e67ce6583ba299157cecb3018ebcdce72449193c7797`.

## Fresh current-main rerun

The stateful workload was rerun on Memguard `bb3634c22ba7ff17e44c7219e26b1da7a5412cca` with vNET `200caf16b2a347992933782493a7bd72775bf198` in [workflow 48644891474](https://github.com/k18labs/memguard/actions/runs/48644891474). The workflow completed successfully on native Linux x64 and Windows x64. Sanitized five-pair JSON is retained for [Linux](linux/current-main-48644891474.json) and [Windows](windows/current-main-48644891474.json).

| Host | System median req/s | Balanced median req/s | Paired ratio (range) | Initial working-set delta | Peak working set: system / Balanced |
|---|---:|---:|---:|---:|---:|
| Linux x64 | 3,754.6 | 156.8 | 0.0417 (0.0414–0.0421) | +12.74 MiB | 8.13 / 31.11 MiB |
| Windows x64 | 3,650.3 | 146.4 | 0.0401 (0.0397–0.0403) | +10.10 MiB | 7.71 / 26.10 MiB |

All runs had matching operation counts and checksum. The current-main Balanced results continue to miss provisional throughput and memory targets and do not close the representative-application gate.

## Reproduction

The manually dispatched workflow pins vNET at the revision above, builds the Memguard shared library and both vNET daemons from source, runs the script unit tests, and stores the empty-state and stateful raw results separately. Raw JSON records OS/runtime, configuration, process binary hashes, Memguard library hash, source revisions, timings, RSS, checksums, and relative log paths; it excludes tokens and absolute paths. Workflow artifacts are retained for 90 days.
