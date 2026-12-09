# Dependency policy

This policy applies to the 0.1 release line. Dependencies are kept small, visible, and separately attributable.

## Runtime and build dependencies

- The native core depends on the platform C++20 toolchain, CMake, and the platform thread library. Windows symbolization uses the operating-system DbgHelp library.
- Linux DWARF symbolization is optional at build time and requires elfutils `libdw`/`libelf` at runtime when enabled. A build without these libraries keeps report parsing and unresolved-frame output available.
- Release packages do not bundle benchmark-only libraries. Mimalloc, jemalloc, SQLite, Scudo, and hardened_malloc are optional study inputs; preload libraries are loaded only in isolated benchmark workers.
- The Rust binding currently has no third-party crate dependencies. Keep `Cargo.lock` committed and run the locked dependency audit in release CI whenever dependencies are added.
- Each new runtime or build dependency must have a documented purpose, supported version range, license, platform availability, and update path before it becomes required. Prefer optional dependencies when the feature can degrade safely and explicitly.

## GitHub Actions

Every action reference in `.github/workflows/` must use a full immutable commit SHA, with the upstream release tag in a comment. Update actions by reviewing the upstream release, replacing the SHA and tag together, and running the affected workflow checks. Do not use floating tags or branches for actions that build, test, attest, or publish artifacts.

## Package inventory and provenance

Release archives include a CycloneDX SBOM listing every installed package file with its SHA-256 digest. CI validates those hashes against the staged package and attaches GitHub provenance and SBOM attestations to each archive. The package SBOM describes files shipped in the archive; external operating-system runtime libraries are documented separately and are not presented as bundled files.
