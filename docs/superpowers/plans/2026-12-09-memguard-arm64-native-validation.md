# Memguard ARM64 Native Validation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add native Linux ARM64 and Windows ARM64 validation for memguard and enable the existing launcher to recognize native ARM64 executables.

**Architecture:** Use GitHub-hosted ARM64 runners so tests execute on the target architecture. The initial launcher-validation phase kept optional offline symbolizers unavailable; a follow-up now enables them only with native function-and-line fixtures and native runner validation. Expand release packaging only after each native CI job passes; retain x64 artifacts and schemas.

**Tech Stack:** C++20, CMake, CTest, GitHub Actions, Rust, ELF `e_machine`, Windows PE machine type.

**Spec:** [DESIGN.md](../../../../DESIGN.md), sections 1, 3, 9, 16, and 18.

## Global Constraints

- macOS development and CI remain deferred by the user.
- Keep existing Linux x86-64 and Windows x86-64 build, tests, and packages working.
- ARM64 claims require complete native runner test results; cross-compilation alone is not validation.
- Offline DWARF/PDB symbolization on ARM64 requires native implementation and function/line fixture validation.
- Do not create a version tag, publish a release, or merge the draft PR.
- Do not add network-fetch steps to normal CMake configure/build or benchmark execution.

## Review Focus

- Linux launcher must accept `EM_AARCH64` and continue rejecting unrelated ELF architectures before starting the child.
- Windows launcher must accept `IMAGE_FILE_MACHINE_ARM64` and continue rejecting unrelated PE architectures.
- The ARM64 runners must select ARM64-native compiler, CMake generator architecture, Rust target, and test executables.
- Linux ARM64 installs `libdw-dev`; native ELF/DWARF resolution must pass function-and-line fixtures. Windows ARM64 uses the native SDK DbgHelp and must pass PE/PDB function-and-line fixtures.
- Release package names, SBOM validation, and attestations must remain bound to the matching architecture artifact.

---

## Tasks

### Task 1: Enable Linux ARM64 native CI and launcher support

**Files:**
- Modify: `src/cli/launcher.cpp`
- Test: launcher architecture checks and `memguard run` integration fixtures
- Modify: `.github/workflows/ci.yml`
- Modify: `CMakeLists.txt` only where ARM64 test registration requires a platform guard

- [x] Add a native test proving an AArch64 ELF fixture is accepted and an unrelated ELF machine is rejected.
- [x] Run the new test on x64 first and confirm architecture-specific expected behavior.
- [x] Accept `EM_AARCH64` in ELF validation without relaxing file type, program-header, or dynamic-link checks.
- [x] Add an `ubuntu-24.04-arm` job with optional benchmark allocators off; build and run the full CTest suite and native Rust tests.
- [x] In the initial launcher-validation phase, keep symbolization unavailable on ARM64 until native symbolizer fixtures are added.
- [x] Commit the Linux ARM64 task after its native hosted run passes.

**Native result:** [CI run 48236417620](https://github.com/k18labs/memguard/actions/runs/48236417620) passed on `ubuntu-24.04-arm`; build, all 61 ARM64 CTest tests, benchmark schema smoke, default Rust integration, and `global-allocator` Rust integration passed. The existing Linux x64 and Windows x64 jobs passed in the same workflow.

### Task 2: Enable Windows ARM64 native CI and launcher support

**Files:**
- Modify: `src/cli/launcher.cpp`
- Test: launcher architecture checks and `memguard run` integration fixtures
- Modify: `.github/workflows/ci.yml`

- [x] Add a native test proving an ARM64 PE fixture is accepted and unrelated machine types are rejected.
- [x] Run the test on existing x64 CI and confirm both accepted-machine paths are pinned.
- [x] Accept `IMAGE_FILE_MACHINE_ARM64` while preserving PE type, import, and dynamic-link requirements.
- [x] Add a `windows-11-vs2026-arm` job using the Visual Studio ARM64 generator architecture; build and run the full native CTest suite and Rust tests for the native target.
- [x] In the initial Windows ARM64 validation phase, keep PDB symbolization unavailable until a native implementation and fixtures exist.
- [x] Commit the Windows ARM64 task after its native hosted run passes.

**Native result:** [CI run 48238156332](https://github.com/k18labs/memguard/actions/runs/48238156332) passed on `windows-11-vs2026-arm`; Visual Studio 2026 configured ARM64, all 61 CTest tests passed, benchmark schema smoke passed, and both Rust configurations passed for `aarch64-pc-windows-msvc`. The same workflow passed Linux ARM64, Linux x64, and Windows x64.

### Task 3: Add validated ARM64 release packages and update support documentation

**Files:**
- Modify: `.github/workflows/release.yml`
- Modify: `README.md`, `SECURITY.md`, `docs/design-coverage.md`, `docs/RELEASING.md`, and `docs/superpowers/plans/2026-12-08-memguard-build.md`

- [x] Extend release builds to Linux ARM64 and Windows ARM64 only after Tasks 1 and 2 pass.
- [x] Ensure archive names distinguish `linux-aarch64` and `windows-aarch64`; validate each SBOM against its matching package and attest each platform artifact.
- [x] Run the release workflow with `workflow_dispatch` to build and attest packages without publishing a tagged release.
- [x] Document native validation results without claiming macOS support.
- [x] Commit the documentation and release-matrix task after build and SBOM checks pass.

**Package result:** [Release workflow run 48239384395](https://github.com/k18labs/memguard/actions/runs/48239384395) completed successfully via `workflow_dispatch` at `5fa23de`. All four native build jobs passed CTest, Rust integration, packaging, and SBOM content/hash validation. The uploaded artifacts are `memguard-linux-x86_64`, `memguard-linux-aarch64`, `memguard-windows-x86_64`, and `memguard-windows-aarch64`; each includes its archive and CycloneDX SBOM. All four provenance and SBOM attestation jobs passed. The tag-only publish job was skipped; no tag or release was created.

## Verification

- Linux x86-64 and Windows x86-64 CI stays green.
- Native Linux ARM64 and Windows ARM64 full CTest and Rust suites pass.
- ARM64 launcher fixtures accept the matching native executable and reject mismatched architectures.
- ARM64 symbolization is enabled only when the platform backend/dependency is available and its native fixture passes.
- Release workflow-dispatch produces correctly named ARM64 archives, valid SBOM hashes, and attestations without creating a GitHub release.

## Decisions

- Native ARM64 CI is in scope because DESIGN.md calls for phased Linux/Windows ARM64 validation and the user deferred macOS only.
- Current runner labels from GitHub Actions documentation: `ubuntu-24.04-arm` and `windows-11-vs2026-arm` (Visual Studio 2026, ARM64).
- ARM64 support claims remain conditional on native workflow results; no macOS target is added.

## Follow-up: ARM64 Offline Symbolization

- [x] Add native ELF and PE fixture checks that confirm each symbolizer test image matches the runner architecture and resolve a function plus source line.
- [x] Enable Linux AArch64 ELF/DWARF support while preserving the 64-bit little-endian ELF checks and no-libdw/32-bit unavailable paths.
- [x] Enable Windows ARM64 PE/PDB support while preserving rejection of unrelated PE machines and mismatched PDB identities.
- [x] Install `libdw-dev` in Linux ARM64 CI and Linux release package builds; document the runtime `libdw`/`libelf` requirement for Linux CLI packages.
- [x] Verify full native x64 and ARM64 CI, including symbol fixtures and CLI captured-frame resolution.

**Native symbolization result:** [CI run 48245154629](https://github.com/k18labs/memguard/actions/runs/48245154629) passed Linux x64/AArch64 DWARF fixtures and Windows x64/ARM64 PDB fixtures. Each fixture resolved the expected function and source line; captured-frame CLI symbolization also passed on all four targets.
