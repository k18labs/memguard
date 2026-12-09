# Changelog

Changes are tracked here as the project develops. The 0.1.0 release candidates are available; no stable release has been published.

## 0.1.0-rc.2 — 2026-12-09

- Published Linux and Windows x86-64 and ARM64 packages with CycloneDX SBOMs and GitHub provenance/SBOM attestations.
- Bounded launcher reads for ELF/PE string tables, pinned all GitHub Actions to immutable commit SHAs, and published fresh native allocator benchmark reports.
- See the [release page](https://github.com/k18labs/memguard/releases/tag/v0.1.0-rc.2), [release validation record](docs/release-validation/2026-12-09-v0.1.0-rc.2.md), and [design coverage](docs/design-coverage.md) for remaining limitations.

## 0.1.0-rc.1 — 2026-12-09

- Published prerelease packages for Linux x86-64, Linux ARM64, Windows x86-64, and Windows ARM64 with CycloneDX SBOMs and GitHub provenance/SBOM attestations.
- Added native DWARF/PDB offline symbolization, bounded fuzz targets for report readers, and strict-mode failure handling for unavailable stack capture.
- See the [release page](https://github.com/k18labs/memguard/releases/tag/v0.1.0-rc.1) and [design coverage](docs/design-coverage.md) for supported-platform scope and remaining limitations.

## Unreleased

- Sharded metadata requested-byte accounting to avoid a global atomic on allocation insert/release, with checked overflow-safe statistics aggregation; documented the paired local benchmark and current four-platform CI validation.
- Added Windows and Linux x86-64 virtual-memory primitives and bounded allocation metadata.
- Added schema-v1 configuration parsing, a guarded one-mapping-per-allocation runtime, and bounded event storage.
- Added C ABI, C++ RAII and allocator adapters, and Rust ownership wrappers.
- Added bounded JSON and SARIF reports, local report summary inspection, and a small-allocation comparison command.
- Added native Windows/Linux CI, package-consumer checks, and C/C++/Rust integration tests.
- macOS implementation and CI remain deferred.
