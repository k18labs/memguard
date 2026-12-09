# Release workflow validation (2026-12-09)

[Workflow run 48329608628](https://github.com/k18labs/memguard/actions/runs/48329608628) completed successfully on the `chore/release-readiness` source commit. The Rust dependency audit passed. Native Release build, CTest, Rust integration, package creation, CycloneDX SBOM generation, SBOM file/hash validation, and signed provenance/SBOM attestations passed for Linux x86-64, Linux ARM64, Windows x86-64, and Windows ARM64.

This was a `workflow_dispatch` run. The version-tag publish job was correctly skipped, so this verifies package production and attestations but does not verify tag-triggered GitHub Release publication. No release tag or release entry was created. The artifacts are available from the Actions run for verification and download.

Attestations establish GitHub build provenance and bind each SBOM to its package. They do not Authenticode-sign Windows binaries. macOS was not built.
