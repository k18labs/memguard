# Release workflow

Pushing a version tag matching `v*` starts `.github/workflows/release.yml`. The workflow audits the locked Rust dependencies, builds and tests Release packages on native Linux and Windows x86-64 and ARM64 runners, installs the CMake package, and attaches a CycloneDX JSON SBOM for each platform archive. Syft is configured to include every installed package file and SHA-256 digest. The workflow verifies each file digest against the installed package contents and rejects missing files or hashes. It publishes the archives and SBOMs as a GitHub Release only after all four platform builds, the audit, and provenance attestations pass. Tags containing a prerelease suffix (for example `v0.1.0-rc.1`) are published as GitHub prereleases; stable tags are published as regular releases. `workflow_dispatch` runs the same audit/build/package/SBOM checks and generates signed provenance attestations without publishing a release.

Fresh main workflow-dispatch validation passed in [run 48333425559](https://github.com/k18labs/memguard/actions/runs/48333425559). Tag-triggered release publication passed in [run 48334872439](https://github.com/k18labs/memguard/actions/runs/48334872439), creating [v0.1.0-rc.1](https://github.com/k18labs/memguard/releases/tag/v0.1.0-rc.1) as a prerelease with Linux x86-64, Linux AArch64, Windows x86-64, and Windows AArch64 packages and SBOMs. Provenance and SBOM attestations are published for every archive; archive attestations have been verified with GitHub CLI.

The second candidate [v0.1.0-rc.2](https://github.com/k18labs/memguard/releases/tag/v0.1.0-rc.2) was built, tested, inventoried, and attested across all four Linux/Windows architectures in [run 48345112222](https://github.com/k18labs/memguard/actions/runs/48345112222). Its prerelease entry existed before the final publish step, so the workflow's create-release command failed; the validated run artifacts were attached to that release afterward. All eight asset digests match the workflow files, and the provenance and SBOM attestations verify. See the [RC2 validation record](release-validation/2026-12-09-v0.1.0-rc.2.md).

Each archive has two signed GitHub attestations: SLSA build provenance linking its digest to the workflow run, and a CycloneDX SBOM predicate bound to that archive. This is provenance verification; it is not Authenticode signing of the Windows binaries. Do not describe the archives as platform code-signed.

Workflow actions are pinned to full immutable commit SHAs under the [dependency policy](dependency-policy.md).

After downloading an archive, verify its provenance from a system with GitHub CLI attestation support:

```sh
gh attestation verify memguard-vX.Y.Z-linux-x86_64.tar.gz --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-linux-aarch64.tar.gz --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-windows-x86_64.zip --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-windows-aarch64.zip --repo k18labs/memguard
gh attestation verify memguard-vX.Y.Z-linux-x86_64.tar.gz --repo k18labs/memguard --predicate-type https://cyclonedx.org/bom
gh attestation verify memguard-vX.Y.Z-linux-aarch64.tar.gz --repo k18labs/memguard --predicate-type https://cyclonedx.org/bom
gh attestation verify memguard-vX.Y.Z-windows-x86_64.zip --repo k18labs/memguard --predicate-type https://cyclonedx.org/bom
gh attestation verify memguard-vX.Y.Z-windows-aarch64.zip --repo k18labs/memguard --predicate-type https://cyclonedx.org/bom
```

The matching `memguard-<platform>.cdx.json` file is included for each archive. Linux x86-64 and AArch64 packages include a CLI built with ELF/DWARF symbolization and therefore require the elfutils `libdw` and `libelf` runtime libraries. Windows x86-64 and ARM64 packages use the Windows SDK's DbgHelp for PE/PDB symbolization. Release candidates must pass all four Linux/Windows native jobs; there is no macOS package or support claim in this workflow.
