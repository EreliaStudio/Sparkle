"""Shared declarative CI configuration."""

from pathlib import Path

REPOSITORY_ROOT = Path(__file__).resolve().parents[3]

_STAGE_VARIANTS = (
    (
        "graphics",
        True,
        (
            ("linux", "ubuntu-24.04", "testReleaseLinux"),
            ("windows", "windows-2022", "testRelease"),
        ),
    ),
    (
        "no-gpu",
        False,
        (
            ("linux-no-gpu", "ubuntu-24.04", "testReleaseLinuxNoGpu"),
            ("windows-no-gpu", "windows-2022", "testReleaseNoGpu"),
        ),
    ),
)

STAGE_VARIANTS = tuple(
    (key, graphics)
    for key, graphics, _ in _STAGE_VARIANTS
)
VARIANTS = [
    {
        "key": key,
        "name": name,
        "os": os,
        "preset": preset,
        "graphics": graphics,
    }
    for key, graphics, platforms in _STAGE_VARIANTS
    for name, os, preset in platforms
]

PUBLIC_HEADER_TARGET = "SparklePublicHeaderChecks"
DOCUMENTATION_FILES = {"LICENSE", "THIRD_PARTY_NOTICES.md", ".gitignore", ".clang-format"}
