#!/usr/bin/env python3
"""Build and verify Sparkle vcpkg consumers using standard vcpkg commands."""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

VARIANT_FEATURES = {
    "default": None,
    "graphics": "graphics",
    "test-library": "test-library",
}


def find_vcpkg() -> str:
    root = os.environ.get("VCPKG_INSTALLATION_ROOT") or os.environ.get("VCPKG_ROOT")
    if root:
        candidate = Path(root) / ("vcpkg.exe" if os.name == "nt" else "vcpkg")
        if candidate.is_file():
            return str(candidate)
    executable = shutil.which("vcpkg")
    if executable:
        return executable
    raise ValueError("vcpkg executable not found; set VCPKG_ROOT or VCPKG_INSTALLATION_ROOT")


def vcpkg_environment() -> dict[str, str]:
    env = os.environ.copy()
    root = env.get("VCPKG_INSTALLATION_ROOT") or env.get("VCPKG_ROOT")
    if root:
        env["VCPKG_ROOT"] = root
    return env


def write_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def dependency(feature: str | None) -> dict:
    result: dict[str, object] = {
        "name": "erelia-sparkle",
        "default-features": False,
    }
    if feature:
        result["features"] = [feature]
    return result


def run(command: list[str], cwd: Path | None = None) -> None:
    print("+", " ".join(command), flush=True)
    subprocess.run(
        command,
        cwd=cwd,
        env=vcpkg_environment(),
        check=True,
    )


def build_cache(args: argparse.Namespace) -> None:
    feature = VARIANT_FEATURES[args.variant]
    work_dir = Path(tempfile.mkdtemp(prefix="sparkle-vcpkg-cache-"))
    try:
        write_json(
            work_dir / "vcpkg.json",
            {
                "name": "sparkle-cache-build",
                "version-string": "0",
                "dependencies": [dependency(feature)],
            },
        )
        write_json(
            work_dir / "vcpkg-configuration.json",
            {
                "default-registry": {
                    "kind": "builtin",
                    "baseline": args.builtin_baseline,
                }
            },
        )
        run(
            [
                find_vcpkg(),
                "install",
                f"--triplet={args.triplet}",
                f"--overlay-ports={args.overlay_ports.resolve()}",
                "--no-print-usage",
            ],
            cwd=work_dir,
        )
    finally:
        shutil.rmtree(work_dir, ignore_errors=True)


def verify_consumer(args: argparse.Namespace) -> None:
    feature = args.feature or None
    work_dir = Path(tempfile.mkdtemp(prefix="sparkle-vcpkg-consumer-"))
    try:
        write_json(
            work_dir / "vcpkg.json",
            {
                "name": "sparkle-consumer",
                "version-string": "0",
                "dependencies": [dependency(feature)],
            },
        )
        write_json(
            work_dir / "vcpkg-configuration.json",
            {
                "default-registry": {
                    "kind": "builtin",
                    "baseline": args.builtin_baseline,
                },
                "registries": [
                    {
                        "kind": "git",
                        "repository": args.registry_repository,
                        "baseline": args.registry_baseline,
                        "packages": ["erelia-*"],
                    }
                ],
            },
        )
        run(
            [
                find_vcpkg(),
                "install",
                f"--triplet={args.triplet}",
                "--only-binarycaching",
                "--no-print-usage",
            ],
            cwd=work_dir,
        )

        fixture_source = args.repo_root.resolve() / "tests" / "Packaging" / args.fixture
        fixture_build = work_dir / "fixture-build"
        installed_prefix = work_dir / "vcpkg_installed" / args.triplet
        cmake_args = [
            "cmake",
            "-S", str(fixture_source),
            "-B", str(fixture_build),
            "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_PREFIX_PATH={installed_prefix}",
        ]
        if os.name == "nt":
            cmake_args.append("-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded")
        run(cmake_args)
        run(["cmake", "--build", str(fixture_build), "--parallel", "4"])
        run(["ctest", "--test-dir", str(fixture_build), "--output-on-failure"])
    finally:
        shutil.rmtree(work_dir, ignore_errors=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)

    cache = subparsers.add_parser("build-cache", help="Build a port variant into the binary cache")
    cache.add_argument("--variant", choices=tuple(VARIANT_FEATURES), required=True)
    cache.add_argument("--triplet", required=True)
    cache.add_argument("--overlay-ports", type=Path, required=True)
    cache.add_argument("--builtin-baseline", required=True)
    cache.set_defaults(handler=build_cache)

    verify = subparsers.add_parser("verify", help="Verify a registry consumer fixture")
    verify.add_argument(
        "--fixture",
        choices=("CoreConsumer", "GraphicsConsumer", "TestLibraryConsumer"),
        required=True,
    )
    verify.add_argument("--triplet", required=True)
    verify.add_argument("--feature", choices=("", "graphics", "test-library"), default="")
    verify.add_argument(
        "--registry-repository",
        default="https://github.com/EreliaStudio/vcpkg-registry.git",
    )
    verify.add_argument("--registry-baseline", required=True)
    verify.add_argument("--builtin-baseline", required=True)
    verify.add_argument("--repo-root", type=Path, default=Path.cwd())
    verify.set_defaults(handler=verify_consumer)

    args = parser.parse_args()
    try:
        args.handler(args)
    except (ValueError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
