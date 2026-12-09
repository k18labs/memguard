# Changelog

Changes are tracked here as the project develops. The first 0.1.0 release candidate is available; no stable release has been published.

## 0.1.0-rc.1 — 2026-12-09

- Published prerelease packages for Linux x86-64, Linux ARM64, Windows x86-64, and Windows ARM64 with CycloneDX SBOMs and GitHub provenance/SBOM attestations.
- Added native DWARF/PDB offline symbolization, bounded fuzz targets for report readers, and strict-mode failure handling for unavailable stack capture.
- See the [release page](https://github.com/k18labs/memguard/releases/tag/v0.1.0-rc.1) and [design coverage](docs/design-coverage.md) for supported-platform scope and remaining limitations.

## Unreleased

- Added Windows and Linux x86-64 virtual-memory primitives and bounded allocation metadata.
- Added schema-v1 configuration parsing, a guarded one-mapping-per-allocation runtime, and bounded event storage.
- Added C ABI, C++ RAII and allocator adapters, and Rust ownership wrappers.
- Added bounded JSON and SARIF reports, local report summary inspection, and a small-allocation comparison command.
- Added native Windows/Linux CI, package-consumer checks, and C/C++/Rust integration tests.
- macOS implementation and CI remain deferred.
