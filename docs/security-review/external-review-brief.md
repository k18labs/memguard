# Independent security review brief

**Review status:** not commissioned; no independent reviewer has assessed this brief or the current source.
**Repository:** `k18labs/memguard`
**Source revision:** record an immutable commit SHA when the reviewer accepts the engagement. The 0.1.0-rc.2 source tag predates later changes and must not be substituted for the reviewed revision.

## Product and threat model

Memguard is an in-process C++20 memory allocator and diagnostics library with a C ABI, C++ and Rust adapters, and a local CLI. Its intended security value is to detect or mitigate supported heap misuse and corruption; it does not isolate a process from hostile code running in that process.

The trusted computing base includes the kernel, platform APIs, compiler/toolchain, and Memguard runtime. Assumed attacker inputs include malformed public API arguments, invalid allocation pointers, TOML configuration, application data that drives allocations, report JSON, local symbol files, and filesystem paths. Arbitrary code execution in the host process, a hostile kernel, and out-of-process containment are outside the product boundary. The complete in-repository scope and limitations are in [DESIGN.md §7](../../DESIGN.md#7-security-model), [§6](../../DESIGN.md#6-runtime-protection-and-coverage), and [§13](../../DESIGN.md#13-diagnostics-and-observability).

## Requested review scope

Review the complete immutable source snapshot and release candidate for at least:

- Allocation arithmetic, alignment, pool and span bookkeeping, metadata integrity, generation checks, cross-thread frees, shutdown/reinitialization, and resource exhaustion.
- Guard-page, redzone, secure-clear, quarantine, fault-classification, and profile-degradation behavior, including the accuracy of stated protections.
- Public C ABI validation, ownership rules, C++ adapter lifetime/exception behavior, and Rust global-allocator initialization/shutdown paths.
- Configuration and report parsers, CLI path handling, offline symbolization input, report output privacy, and filesystem permissions.
- Concurrency and fault-handler behavior, especially lock ordering, async-signal/exception safety, bounded work, and races during lifecycle transitions.
- Build and release workflows, action pinning, package contents, SBOM/provenance handling, dependencies, and platform-specific security assumptions.

Please identify unsupported or unverified assumptions and test high-impact findings on every supported platform where practical. Do not include macOS in the review scope: it is deferred by the project owner. Linux x86-64/AArch64 and Windows x86-64/ARM64 are the supported platform set; see the [validated support matrix](../platform/support-matrix.md).

## Materials to provide

At engagement time, provide the reviewer:

1. The full source archive and exact Git commit SHA.
2. The exact release-candidate package(s), their SHA-256 digests, SBOMs, and provenance attestations.
3. [DESIGN.md](../../DESIGN.md), the [C ABI policy](../api/abi-policy.md), the [C ABI contract](../api/c-abi.md), the [support matrix](../platform/support-matrix.md), and the [dependency policy](../dependency-policy.md).
4. This threat-model summary and the current [release validation records](../release-validation/).
5. The internal [partial review follow-up](2026-12-09-internal-review-bc201ef.md) and [source-only scan report](2026-12-09-source-only/report.md), clearly labeled as internal supporting material.

The source revision and package digest must match the review target. The published `v0.1.0-rc.2` release is an older candidate; use it only if the reviewer explicitly agrees to that scope. Do not describe the current project as independently reviewed until an external report names the reviewed commit and scope.

## Expected deliverable from reviewer

Request a written report identifying the exact commit and package digests, reviewer qualifications and methodology, platforms/configurations examined, files or components omitted, findings with severity and reproducible evidence, remediation/retest results, residual risks, and a clear statement of what the review does not establish. Track every finding to a fix or documented acceptance before production security claims.

## Current limitations

- No independent reviewer is engaged and no external report exists.
- The latest stable ABI baseline, representative application performance, allocator-wide fragmentation comparison, and legal name clearance remain separate release gates.
- Internal scans, CodeQL, sanitizer runs, CI, fuzz smoke tests, and package checks support an independent review but cannot replace it.
