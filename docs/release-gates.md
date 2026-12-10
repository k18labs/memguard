# Stable release gate checklist

This checklist turns the gates in [`DESIGN.md`](../DESIGN.md) into reviewable evidence requirements. A checked box requires a committed evidence link. The current 0.1.0 release candidates do not imply that any stable-release gate is closed.

| Gate | Exit evidence | Status |
|---|---|---|
| Stable ABI baseline | Public C ABI inventory and frozen symbol/numeric/layout/ownership/error contract; versioning policy; ABI/API snapshot checks and public consumer tests on the 1.0 candidate; a baseline generated from and tied to the exact 1.0 release package; published baseline version. The first stable release has no prior stable ABI to compare. Subsequent stable releases must add compatibility checks against the preceding stable major baseline. | Open |
| Allocator thresholds and fragmentation | Workload-derived size-class/span/cache/quarantine/guard policy; equivalent-setting allocator comparison; whole-process memory and allocator-wide fragmentation measures where available; raw repeated data and methodology. | Open |
| Representative application performance | At least one representative Linux and one Windows application workload with allocator on/off, matched inputs and profiles, five paired repetitions per configuration, runtime or throughput, p50/p95/p99 latency where applicable, initial and peak RSS, failure behavior, and comparison to §14 provisional targets. The vNET control-plane workload has empty-state evidence on native Linux and Windows, and initial populated-state evidence on native Linux and Windows; the Balanced paired throughput ratios were 0.040 and 0.035, with median initial-working-set increases of 12.71 MiB and 10.01 MiB. A same-workload diagnostic Performance-profile control reached 0.912 on Linux and 0.968 on Windows, but increased initial working set by 9.89 MiB and 8.60 MiB and changes several protection settings at once. These results identify optimization leads but do not establish that targets or equivalent protection coverage are met, and the workload does not represent dataplane behavior. The gate remains open; see the [vNET benchmarks](benchmark-results/README.md). | Open |
| Independent security review | Independent qualified reviewer; full source, threat model, supported configurations and dependency inventory reviewed; findings dispositioned; scope and limitations summary published. The [review brief](security-review/external-review-brief.md) is prepared, but no independent review has occurred. Internal Codex scans and CodeQL are supporting evidence only. | Open |
| Legal name clearance | Worldwide/all intended markets and the software goods/services are defined; current official-register and company/name searches cover each intended market; qualified counsel provides a documented opinion addressing the name and relevant marks. The product scope and known exact-name software lead are recorded in the [preliminary screen](legal/name-clearance-screening.md); this does not close the gate. | Open |
| Tagged release verification | Exact tag commit passes supported Linux and Windows native tests, compatibility and package-consumer checks, dependency audit, SBOM validation, provenance verification, and artifact digest verification. macOS is excluded per user direction. | Open |

## Current supporting evidence

- Native Linux and Windows x64/ARM64 CI, package checks, SBOMs and attestations are recorded in [`design-coverage.md`](design-coverage.md) and [`release-validation/`](release-validation/).
- Allocator microbenchmarks and their limits are recorded in [`benchmark-results/`](benchmark-results/). They do not yet meet the representative application or allocator-wide fragmentation gates above.
- Internal security scan snapshots and remediation records are in [`security-review/`](security-review/). They are not independent external assurance.
- The [independent review brief](security-review/external-review-brief.md) lists the materials and review scope to provide when an external reviewer is engaged.
- Worldwide intended markets have been specified. The working goods/services scope and known same-name software lead are in [`legal/name-clearance-screening.md`](legal/name-clearance-screening.md). Official-register coverage and qualified-counsel review across all intended markets are still required; the public-screening limits are also recorded in [`DESIGN.md`](../DESIGN.md#23-open-decisions-and-limitations).

## Deferred by user direction

- macOS implementation, CI, benchmarks and release support remain deferred. Do not include macOS in acceptance criteria unless the user explicitly changes this direction.
- Broader K18Labs integrations remain outside the current MVP; the optional vNET allocator integration is documented separately in `DESIGN.md`.
