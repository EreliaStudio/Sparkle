#!/usr/bin/env python3
"""Render the standard Erelia vcpkg port for a Sparkle source revision."""

import argparse
import hashlib
import json
import shutil
import sys
import urllib.request
from pathlib import Path

ARCHIVE_URL = "https://github.com/EreliaStudio/Sparkle/archive/{ref}.tar.gz"
TEMPLATE_DIR = Path(__file__).resolve().parent.parent / "vcpkg"


def archive_sha512(ref: str) -> str:
    request = urllib.request.Request(
        ARCHIVE_URL.format(ref=ref),
        headers={"User-Agent": "sparkle-vcpkg-port"},
    )
    digest = hashlib.sha512()
    with urllib.request.urlopen(request, timeout=120) as response:
        for chunk in iter(lambda: response.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def render_port(repo: Path, ref: str, output: Path, sha512: str | None = None) -> str:
    version = f"{base_version(repo)}-g{ref[:12]}"
    sha512 = sha512 or archive_sha512(ref)

    if output.exists():
        shutil.rmtree(output)
    output.mkdir(parents=True)

    portfile = (TEMPLATE_DIR / "portfile.cmake.in").read_text(encoding="utf-8")
    portfile = portfile.replace("@SPARKLE_SOURCE_REF@", ref)
    portfile = portfile.replace("@SPARKLE_SOURCE_SHA512@", sha512)
    (output / "portfile.cmake").write_text(portfile, encoding="utf-8", newline="\n")

    manifest = (TEMPLATE_DIR / "vcpkg.json.in").read_text(encoding="utf-8")
    manifest = manifest.replace("@SPARKLE_VERSION_STRING@", version)
    (output / "vcpkg.json").write_text(manifest, encoding="utf-8", newline="\n")

    shutil.copyfile(TEMPLATE_DIR / "usage", output / "usage")
    return version


def base_version(repo: Path) -> str:
    manifest = json.loads((repo / "vcpkg.json").read_text(encoding="utf-8"))
    return str(manifest["version"])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)

    render = subparsers.add_parser("render", help="Render the port directory")
    render.add_argument("--repo", type=Path, default=Path.cwd())
    render.add_argument("--ref", required=True)
    render.add_argument("--output", type=Path, required=True)
    render.add_argument("--sha512")

    args = parser.parse_args()
    try:
        version = render_port(
            repo=args.repo.resolve(),
            ref=args.ref,
            output=args.output.resolve(),
            sha512=args.sha512,
        )
    except ValueError as error:
        print(str(error), file=sys.stderr)
        return 1
    print(version)
    return 0


if __name__ == "__main__":
    sys.exit(main())
