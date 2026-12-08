"""Reject incomplete CycloneDX package manifests before publishing an archive."""

import json
import hashlib
import sys
from pathlib import Path
from pathlib import PurePosixPath


def walk_components(components):
    for component in components:
        yield component
        yield from walk_components(component.get("components", []))


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: validate_sbom.py SBOM.json PACKAGE_DIRECTORY")
    sbom = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    if sbom.get("bomFormat") != "CycloneDX" or not isinstance(sbom.get("components"), list):
        raise SystemExit("SBOM must be CycloneDX JSON with a components array")

    components = list(walk_components(sbom["components"]))
    if not components:
        raise SystemExit("SBOM contains no components")

    package_root = Path(sys.argv[2]).resolve()
    file_components = [component for component in components if component.get("type") == "file"]
    if not file_components:
        raise SystemExit("SBOM contains no file components")

    seen_files = set()
    for component in file_components:
        name = component.get("name", "")
        relative_path = PurePosixPath(name.lstrip("/"))
        if not name or relative_path.is_absolute() or ".." in relative_path.parts:
            raise SystemExit(f"SBOM has an unsafe or empty file path: {name!r}")
        file_path = package_root.joinpath(*relative_path.parts).resolve()
        if not file_path.is_relative_to(package_root) or not file_path.is_file():
            raise SystemExit(f"SBOM file is missing from the package: {name}")

        sha256_values = [
            digest.get("content", "").lower()
            for digest in component.get("hashes", [])
            if digest.get("alg", "").upper().replace("_", "-") == "SHA-256"
        ]
        actual_sha256 = hashlib.sha256(file_path.read_bytes()).hexdigest()
        if actual_sha256 not in sha256_values:
            raise SystemExit(f"SBOM SHA-256 does not match the packaged file: {name}")
        seen_files.add(relative_path.as_posix())

    packaged_files = {
        path.relative_to(package_root).as_posix()
        for path in package_root.rglob("*")
        if path.is_file() and not path.is_symlink()
    }
    missing_files = packaged_files - seen_files
    if missing_files:
        raise SystemExit(f"SBOM omits packaged files: {', '.join(sorted(missing_files))}")

    print(f"Validated CycloneDX SBOM: {len(components)} components, "
          f"{len(file_components)} packaged files hashed and matched")


if __name__ == "__main__":
    main()
