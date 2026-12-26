"""Shared declarative CI configuration."""

from pathlib import Path

REPOSITORY_ROOT = Path(__file__).resolve().parents[3]

VARIANTS = [
    {
        "key": "graphics",
        "name": "linux",
        "os": "ubuntu-24.04",
        "preset": "testReleaseLinux",
        "graphics": True,
    },
    {
        "key": "graphics",
        "name": "windows",
        "os": "windows-2022",
        "preset": "testRelease",
        "graphics": True,
    },
    {
        "key": "no-gpu",
        "name": "linux-no-gpu",
        "os": "ubuntu-24.04",
        "preset": "testReleaseLinuxNoGpu",
        "graphics": False,
    },
    {
        "key": "no-gpu",
        "name": "windows-no-gpu",
        "os": "windows-2022",
        "preset": "testReleaseNoGpu",
        "graphics": False,
    },
]

STAGE_VARIANT_KEYS = ("graphics", "no-gpu")

SUPPORT_LABEL_PREFIXES = ("module-public-", "module-test-")
PUBLIC_HEADER_TARGET = "SparklePublicHeaderChecks"
DOCUMENTATION_FILES = {"LICENSE", "THIRD_PARTY_NOTICES.md", ".gitignore", ".clang-format"}
