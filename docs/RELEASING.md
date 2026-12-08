# Release workflow

Pushing a version tag matching `v*` starts `.github/workflows/release.yml`. The workflow audits the locked Rust dependencies, builds and tests Release packages on native Linux x86-64 and Windows x86-64 runners, installs the CMake package, and attaches a CycloneDX JSON SBOM for each platform archive. Syft is configured to include every installed package file and SHA-256 digest. The workflow verifies each file digest against the installed package contents and rejects missing files or hashes. It publishes the archives and SBOMs as a GitHub Release only after both platform builds, the audit, and provenance attestations pass. `workflow_dispatch` runs the same audit/build/package/SBOM checks and generates signed provenance attestations without publishing a release.

Each archive has two signed GitHub attestations: SLSA build provenance linking its digest to the workflow run, and a CycloneDX SBOM predicate bound to that archive. This is provenance verification; it is not Authenticode signing of the Windows binaries. Do not describe the archives as platform code-signed.

After downloading an archive, verify its provenance from a system with GitHub CLI attestation support:

```sh
gh attestation verify memguard-vX.Y.Z-linux-x86_64.tar.gz --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-windows-x86_64.zip --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-linux-x86_64.tar.gz --repo k18labs/memguard --predicate-type https://cyclonedx.org/bom
gh attestation verify memguard-vX.Y.Z-windows-x86_64.zip --repo k18labs/memguard --predicate-type https://cyclonedx.org/bom
```

The matching `memguard-linux-x86_64.cdx.json` or `memguard-windows-x86_64.cdx.json` file is included in the same release. Release candidates must pass the Linux and Windows native jobs; there is no macOS package or support claim in this workflow.
