# Stateful vNET daemon benchmark implementation plan

> **For agentic workers:** Implement this plan task by task with test-first changes and reviewable commits.

**Goal:** Add a deterministic populated-database read workload to the approved vNET daemon benchmark on native Linux and Windows.

**Architecture:** Extend the existing Python benchmark runner with a fixed network/endpoint seed phase and a mixed authenticated read trace. Run the same schema checks in the manually dispatched workflow on both operating systems, retaining separate raw evidence from the existing empty-database benchmark.

**Tech Stack:** Python 3.12 standard library, GitHub Actions, CMake, Cargo, vNET daemon API.

**Spec:** `DESIGN.md` §§14, 16, 18 and `docs/superpowers/specs/2026-12-09-memguard-benchmark-comparisons-design.md`; user-selected scope is paired vNET daemon API measurements on Windows and Linux.

## Global Constraints

- Run paired system/Balanced measurements with identical deterministic data and request traces.
- Retain five pairs, four workers, 1,000 requests per worker, and per-process RSS/latency reporting.
- Seed below vNET's 120 mutations per 60 second ordinary API limit.
- Build Memguard from the checked-out source and pin vNET source.
- Keep macOS deferred; do not weaken the Balanced profile or claim target completion from this workload alone.
- Do not serialize tokens, absolute paths, or database contents into result JSON.

## Review Focus

- Seed mutations exceed daemon rate limits: test the chosen seed bounds and fail before starting a process when invalid.
- Expected and observed database contents differ: validate counts for each read response and preserve the result checksum.
- Request traces vary by worker scheduling: derive request selection solely from the per-worker operation index and fixed dataset size.
- One platform's daemon or shared library is loaded incorrectly: build and run the same seed/read validation in both native workflow jobs.
- Empty-state and stateful results become mixed: label workload identity and record the dataset shape in every raw result.

---

### Task 1: Add deterministic state seeding and read trace

**Files:** `scripts/benchmark_vnetd_api.py`, `tests/scripts/test_benchmark_vnetd_api.py`.

- [x] Add tests for deterministic network/subnet documents, mutation-bound validation, response validation, and the three-operation read rotation.
- [x] Run the focused tests and confirm the new behavior fails before implementation.
- [x] Implement optional `--workload stateful-reads`, `--networks 16`, and `--endpoints-per-network 3`; keep current empty-list default unchanged.
- [x] Seed networks and endpoints through authenticated daemon API calls before sampling; benchmark list, one-network, and endpoint-list reads with an identical stable selection trace.
- [x] Emit workload id, state counts, operation counts, and deterministic checksum; avoid writing tokens and absolute local paths.
- [x] Run focused tests and five-pair smoke benchmarks against current Windows daemon binaries; validate responses, matching logical results, and legacy empty-state mode. These shortened repetitions validate the harness only.

### Task 2: Validate native Linux and Windows in the workflow

**Files:** `.github/workflows/vnetd-application-benchmark.yml`, evidence README and benchmark index.

- [x] Add native Windows x64 job mirroring the pinned Linux build, installing the Memguard DLL and invoking Cargo with the Windows native library path.
- [x] Run both benchmark workload modes in CI artifacts, with workload-specific separate result files.
- [x] Exercise script unit tests on the supported Python version in both jobs.
- [x] Dispatch workflow, inspect both artifacts, calculate paired medians/dispersion, and verify database counts/checksums and binary/library/source hashes. Linux and Windows jobs passed in [run 48629820206](https://github.com/k18labs/memguard/actions/runs/48629820206).
- [x] Publish both-platform raw results and methodology; report whether targets are met without changing thresholds or calling this dataplane evidence. See [the report](../../benchmark-results/2026-12-10-vnetd-stateful/README.md); both platform results miss provisional goals.

## Acceptance

- Both workloads preserve the existing output fields and pass response validation.
- Stateful workload reads deterministic populated SQLite-backed state on native Linux and Windows.
- Five paired runs per platform complete with raw per-run latency and RSS, build provenance, and no secrets or absolute paths.
- The benchmark remains evidence for one vNET control-plane path only; it does not close the broader representative application gate or allocator-wide fragmentation gate.
