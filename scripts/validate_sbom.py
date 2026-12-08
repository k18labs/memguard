"""Reject incomplete CycloneDX package manifests before publishing an archive."""

import json
import sys
from pathlib import Path


def walk_components(components):
    for component in components:
        yield component
        yield from walk_components(component.get("components", []))


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: validate_sbom.py SBOM.json")
    sbom = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    if sbom.get("bomFormat") != "CycloneDX" or not isinstance(sbom.get("components"), list):
        raise SystemExit("SBOM must be CycloneDX JSON with a components array")

    components = list(walk_components(sbom["components"]))
    if not components:
        raise SystemExit("SBOM contains no components")

    sha256_values = [
        digest.get("content", "")
        for component in components
        for digest in component.get("hashes", [])
        if digest.get("alg", "").upper().replace("_", "-") == "SHA-256"
    ]
    if not sha256_values or any(not value or set(value) == {"0"} for value in sha256_values):
        raise SystemExit("SBOM must contain non-placeholder SHA-256 component hashes")

    print(f"Validated CycloneDX SBOM: {len(components)} components, {len(sha256_values)} SHA-256 hashes")


if __name__ == "__main__":
    main()
