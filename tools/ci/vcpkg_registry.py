#!/usr/bin/env python3
"""Generate the Sparkle vcpkg port and publish it into a vcpkg Git registry."""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import urllib.request
from pathlib import Path

ARCHIVE_URL = "https://github.com/EreliaStudio/Sparkle/archive/{ref}.tar.gz"
TEMPLATE_DIR = Path(__file__).resolve().parent.parent / "vcpkg-registry"
PORT_NAME = "erelia-sparkle"


def run_git(repo: Path, *args: str, env: dict[str, str] | None = None) -> str:
    result = subprocess.run(
        ["git", "-C", str(repo), *args],
        check=True,
        capture_output=True,
        text=True,
        env=env,
    )
    return result.stdout.strip()


def base_version(repo: Path) -> str:
    manifest = json.loads((repo / "vcpkg.json").read_text(encoding="utf-8"))
    return str(manifest["version"])


def version_string_for(repo: Path, ref: str) -> str:
    return f"{base_version(repo)}-g{ref[:12]}"


def archive_sha512(ref: str) -> str:
    url = ARCHIVE_URL.format(ref=ref)
    request = urllib.request.Request(url, headers={"User-Agent": "sparkle-vcpkg-registry"})
    digest = hashlib.sha512()
    with urllib.request.urlopen(request, timeout=120) as response:
        for chunk in iter(lambda: response.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def render_port(repo: Path, ref: str, sha512: str, output: Path) -> str:
    port_dir = output / PORT_NAME
    if port_dir.exists():
        shutil.rmtree(port_dir)
    port_dir.mkdir(parents=True)

    version_string = version_string_for(repo, ref)
    portfile = (TEMPLATE_DIR / "portfile.cmake.in").read_text(encoding="utf-8")
    portfile = portfile.replace("@SPARKLE_SOURCE_REF@", ref)
    portfile = portfile.replace("@SPARKLE_SOURCE_SHA512@", sha512)
    (port_dir / "portfile.cmake").write_text(portfile, encoding="utf-8", newline="\n")

    manifest = (TEMPLATE_DIR / "vcpkg.json.in").read_text(encoding="utf-8")
    manifest = manifest.replace("@SPARKLE_VERSION_STRING@", version_string)
    (port_dir / "vcpkg.json").write_text(manifest, encoding="utf-8", newline="\n")

    usage = (repo / "ports" / PORT_NAME / "usage").read_text(encoding="utf-8")
    (port_dir / "usage").write_text(usage, encoding="utf-8", newline="\n")
    return version_string


def write_json(path: Path, value: object) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8", newline="\n")


def update_registry(repo: Path, ref: str, sha512: str, registry: Path) -> str:
    version_string = render_port(repo, ref, sha512, registry / "ports")
    run_git(registry, "add", "--", f"ports/{PORT_NAME}")
    tree = run_git(registry, "write-tree", f"--prefix=ports/{PORT_NAME}")

    versions_path = registry / "versions" / f"{PORT_NAME[0]}-" / f"{PORT_NAME}.json"
    versions: list[dict[str, str]] = []
    if versions_path.exists():
        versions = list(json.loads(versions_path.read_text(encoding="utf-8")).get("versions", []))
    versions = [entry for entry in versions if entry.get("version-string") != version_string]
    versions.insert(0, {"git-tree": tree, "version-string": version_string})
    write_json(versions_path, {"versions": versions})

    baseline_path = registry / "versions" / "baseline.json"
    baseline: dict[str, dict[str, object]] = {"default": {}}
    if baseline_path.exists():
        baseline = json.loads(baseline_path.read_text(encoding="utf-8"))
    baseline.setdefault("default", {})[PORT_NAME] = {
        "baseline": version_string,
        "port-version": 0,
    }
    write_json(baseline_path, baseline)
    return version_string


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)

    generate = subparsers.add_parser("generate-port", help="Render the registry port into an overlay directory")
    generate.add_argument("--repo", type=Path, default=Path.cwd())
    generate.add_argument("--ref", required=True)
    generate.add_argument("--output", type=Path, required=True)
    generate.add_argument("--sha512", default=None)

    update = subparsers.add_parser("update-registry", help="Update a vcpkg Git registry worktree")
    update.add_argument("--repo", type=Path, default=Path.cwd())
    update.add_argument("--ref", required=True)
    update.add_argument("--registry", type=Path, required=True)
    update.add_argument("--sha512", default=None)

    args = parser.parse_args()
    repo = args.repo.resolve()
    sha512 = args.sha512 or archive_sha512(args.ref)
    if len(sha512) != 128:
        parser.error("SHA512 must be 128 hexadecimal characters")

    if args.command == "generate-port":
        version_string = render_port(repo, args.ref, sha512, args.output.resolve())
    else:
        version_string = update_registry(repo, args.ref, sha512, args.registry.resolve())

    print(f"version-string={version_string}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
