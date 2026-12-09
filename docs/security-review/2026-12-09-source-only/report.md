# Security Review: memguard

## Scope

Whole repository current-source Standard scan focused on Linux and Windows allocator/API/configuration, reporting, CLI, language adapters, and release automation. macOS excluded by explicit user direction.

- Scan mode: repository
- Target kind: directory\_snapshot
- Target ID: target\_sha256\_221d4f140f7d40828c91b4a92faf53af7747929e36237cbdb5f03444ad944ef1
- Snapshot digest: codex-security-snapshot/v1:sha256:5b8abe9217d3953138321c1219c8b1b24cb81287bfcbdc24d9db1b19b6580142
- Included paths: .
- Excluded paths: none
- Artifacts reviewed: SECURITY.md, README.md, include/memguard/memguard.h, include/memguard/alloc/allocator.hpp, include/memguard/meta/metadata\_store.hpp, src/abi/c\_api.cpp, src/alloc/allocator.cpp, src/alloc/slab\_pool.cpp, src/alloc/span\_pool.cpp, src/meta/metadata\_store.cpp, src/policy/config.cpp, src/platform/fault\_region\_registry.cpp, src/platform/emergency\_report.cpp, src/platform/virtual\_memory.cpp, src/platform/stack\_trace.cpp, src/report/atomic\_report.cpp, src/report/json\_report.cpp, src/cli/main.cpp, src/cli/launcher.cpp, src/cli/symbolization\_report.cpp, src/symbol/linux\_symbolizer.cpp, src/symbol/windows\_symbolizer.cpp, bindings/rust/src/lib.rs, bindings/rust/src/global\_allocator.rs, .github/workflows/ci.yml, .github/workflows/release.yml, scripts/run\_benchmark\_study.py, Cargo.lock, bindings/rust/Cargo.lock, tests/fuzz

Limitations and exclusions:
- No independent reviewer or external security service was used.
- Linked organization security policy and current upstream dependency advisories were not fetched.
- Fuzz harnesses and malformed ELF/PE/PDB fixtures were not executed in this scan.
- Credential searches covered common private-key and provider token patterns and are not a guarantee that all secret forms are absent.
- Excluded macOS implementation and validation: Excluded from review
- Excluded out/\*\*, build/\*\*, target/\*\*, .git/\*\*: Excluded from review
- Excluded Linked K18Labs organization SECURITY.md: Excluded from review

### Scan Summary

| Field | Value |
| --- | --- |
| Scan outcome | completed |
| Reportable findings | 0 |
| Severity mix | none |
| Confidence mix | none |
| Validation mode | read-only offline source review; no binaries or tests executed |

Canonical artifacts: `scan-manifest.json` and `findings.json`. This report is a deterministic projection of those files.

## Threat Model

Memguard is an in-process Linux/Windows allocator and diagnostics library exposed through a public C ABI, C++/Rust wrappers, configuration parsing, and local CLI report/symbolization commands. Main assets are allocator lifecycle and metadata integrity, process availability under malformed or exhausted inputs, protection state and honest fault classification, and confidentiality of reports and local files. Trust boundaries include untrusted API arguments and allocation pointers, TOML bytes, diagnostic event producers and bounded queues, local report/symbol files, OS virtual-memory/fault APIs, and Rust global-allocator ownership transitions. Attackers may control application data that drives allocation/configuration/report content and may call public APIs with malformed values. Arbitrary code execution in the host process, a hostile kernel, and out-of-process containment are outside the product's stated security boundary. Review focused on validation-before-use, ownership/generation checks, bounds and arithmetic, concurrency/lifecycle transitions, filesystem access, fault-handler safety, and release workflow permissions.

### Assets

- Allocator metadata, allocation ownership and lifecycle state
- Process availability and bounded memory/resource use
- Protection configuration and enforcement state
- Diagnostic report integrity, completeness and confidentiality
- Host process integrity at the library boundary

### Trust Boundaries

- Public C ABI and C++/Rust adapters into native allocator state
- TOML configuration input into validated runtime policy
- Allocator and metadata pools across concurrent callers
- Fault notification registry between normal code and OS exception/signal handling
- Bounded diagnostic event queue into JSON/SARIF report serialization
- CLI report and explicit local symbol-image inputs

### Attacker Capabilities

- Control application data that reaches allocation sizes, alignments, pointers, and configuration content
- Invoke public C ABI operations with invalid or stale pointers and boundary values
- Supply malformed local report and symbol files to the CLI
- Cause ordinary resource pressure within configured and host limits

## Findings

### No findings

No findings were reported.
