# Benchmark evidence index

## Application workloads

- [vNET authenticated control-plane API: Memguard Balanced vs system allocator](2026-12-09-vnetd-control-plane/README.md) — five paired repetitions on native Linux, Windows, and WSL2; the Balanced profile misses provisional throughput and initial-RSS targets. See the report for platform and workload limits.
- [vNET profile comparison](2026-12-09-vnetd-profile-isolation/README.md) — diagnostic Performance-profile controls on Windows and WSL2. Throughput is near system allocator, but the initial-RSS target is still missed. This does not establish which individual protection or allocator mechanism causes the difference.
- [vNET configuration-validation CLI](2026-12-09-vnet-validation-win-x64/README.md) — paired Windows process-startup/config-parsing measurements; not a network workload.

- [vNET authenticated stateful control-plane reads](2026-12-10-vnetd-stateful/README.md) — five paired native Linux and Windows measurements over 16 networks and 48 endpoints; severe Balanced-profile throughput and RSS overhead. This is still control-plane evidence, not dataplane evidence.
- [vNET stateful Performance-profile diagnostic](2026-12-10-vnetd-profile-diagnostic/README.md) — five paired native Linux and Windows diagnostic runs using the same stateful request mix. Throughput ratios improved to 0.912 and 0.968, while initial working-set deltas remain +9.89 MiB and +8.60 MiB. This profile changes protection settings and does not identify one causal mechanism or close the representative-application gate.

## Allocator studies

- [Staged fragmentation process-residency evidence](2026-12-10-fragmentation-staged-residency/README.md) — seven native Linux and Windows x64 repeats across supported benchmark backends. It adds whole-process RSS before and at staged holes, while allocator-wide fragmentation remains unmeasured.
- [Latest native Linux and Windows x86-64 study](2026-12-09-ci-483828/README.md)
- [Earlier native allocator studies](2026-12-09-ci-48356069094/README.md) and [run 48342339092](2026-12-09-ci-48342339092/README.md)
- [WSL2 scaling baseline](2026-12-09-local-wsl-pair-scaling/README.md)
- [WSL2 metadata-accounting comparison](2026-12-09-local-wsl-metadata-sharding/README.md)
- [Paired Windows fast-release transition study](2026-12-09-local-fast-release-transition-paired/README.md)

These studies have different workloads and scopes. Harness results do not close the representative application-performance or allocator-wide fragmentation gates; consult each report for methodology, raw data, and limitations.
