# Release workflow

Pushing a version tag matching `v*` starts `.github/workflows/release.yml`. The workflow audits the locked Rust dependencies, builds and tests Release packages on native Linux x86-64 and Windows x86-64 runners, installs the CMake package, and attaches a CycloneDX JSON SBOM for each platform archive. Syft is configured to include every installed package file and SHA-256 digest. The workflow rejects SBOMs that have no components or contain missing/placeholder SHA-256 hashes. It publishes the archives and SBOMs as a GitHub Release only after both platform builds and the audit pass. `workflow_dispatch` runs the same build, test, audit, and package steps without publishing a release.

Each archive has a signed GitHub build provenance attestation that links its digest to the workflow run. The attestation also covers the archive's SBOM. This is provenance verification; it is not Authenticode signing of the Windows binaries. Do not describe the archives as platform code-signed.

After downloading an archive, verify its provenance from a system with GitHub CLI attestation support:

```sh
gh attestation verify memguard-vX.Y.Z-linux-x86_64.tar.gz --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-windows-x86_64.zip --repo k18labs/memguard
```

The matching `memguard-linux-x86_64.cdx.json` or `memguard-windows-x86_64.cdx.json` file is included in the same release. Release candidates must pass the Linux and Windows native jobs; there is no macOS package or support claim in this workflow.
