# Native Linux allocator study

`.github/workflows/benchmark-study.yml` defines a separate `workflow_dispatch`-only study on the native GitHub Actions `ubuntu-24.04` x86-64 runner. It does not change normal CI or release workflows.

The workflow installs the local mimalloc and jemalloc development packages and Clang 18 compiler-rt. If the Scudo standalone shared runtime is present, the study includes it through the benchmark CLI's explicit child-only library mapping. Each Scudo worker confirms the runtime is already loaded with `dlopen(..., RTLD_NOLOAD)` before measuring. The study compares `system_malloc`, `memguard`, `mimalloc`, `jemalloc`, and Scudo when available, across pair, churn, request-cache, and route-index workloads at one and four workers, with seven repeats per allocator and scenario. The fragmentation workload runs at one worker because its staged allocator snapshot is intentionally taken without concurrent mutations.

Memguard runs in its `performance` profile with optional diagnostics, guards, redzones, quarantine, and stack tracing disabled. The study measures the runtime cost of memguard's allocator and ownership metadata; it does not compare equal protection coverage against the other allocators.

The study includes a `route-index` application-shaped workload: each worker builds a 512-entry route/configuration index, then performs deterministic lookups with 20% value updates. The timed interval includes index construction and requests. The result records requests, allocator calls, update count, checksum, sampled latency, and memory statistics. This is a synthetic in-process workload for exercising the benchmark harness; it is not an external application and does not establish representative application performance.

The `fragmentation` workload allocates 512 varied medium blocks, frees alternating blocks, then runs deterministic allocate/free probes while half of the original blocks remain live. It records the checksum and probes per second. Memguard also reports span free bytes, largest free range, fragmented free bytes, live bytes and live allocations from a snapshot at that staged point; allocator-internal counters are `null` for other backends. Process peak RSS is separate and is not used as a fragmentation proxy. The ordinary allocator counters are sampled after cleanup, so their `after_run` values describe the cleaned-up state rather than the staged holes.

The runner has a 15-minute limit for each scenario command and the Actions job is limited to 120 minutes. It checks requested iteration/repeat/worker counts, allocator coverage, and result counts. For request-cache, route-index, and fragmentation, it also verifies identical logical counts and checksums across every allocator and repeat. It writes raw scenario JSON, exact package/toolchain/host metadata, and a summary with throughput relative to `system_malloc`, p50/p95/p99 sampled operation latency, per-run peak RSS, allocator virtual reservation and fragmentation estimates, and repeat dispersion. Timing values are informational and have no pass/fail threshold.

The manual workflow is currently on the open `feat/offline-symbolization` pull request branch. GitHub only allows it to be manually dispatched after the workflow file is available from the repository's default branch. The existing PR CI workflow also provides an equivalent Linux job gated by the `benchmark-study` label; the label must be present when a PR synchronize event runs. The first hosted study completed successfully in [run 48264272752](https://github.com/k18labs/memguard/actions/runs/48264272752); its reproducible results and raw data are recorded in [the 2026-12-09 report](2026-12-09-ci-48264272752/README.md). The earlier WSL2 benchmark run is too noisy for comparative claims. Section 14 of `DESIGN.md` remains partial until additional native repeats and broader application evidence are available.

After the workflow reaches the default branch, start it from the Actions tab or run:

```sh
gh workflow run benchmark-study.yml --ref main
```

Download the artifact named `memguard-linux-x64-benchmark-study-<run-id>` from that run to inspect `summary.md`, `summary.json`, `metadata.json`, and the nine per-scenario files under `raw/`.
