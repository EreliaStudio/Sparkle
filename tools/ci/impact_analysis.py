"""Select Sparkle CI jobs from changed repository paths.

Production path changes propagate through the layer dependency DAG. Test-only
changes select the test job that owns the modified sources. The ownership below
mirrors the suites validated by tests/Core/CMakeLists.txt and
tests/Graphics/CMakeLists.txt.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import re
import sys
from typing import Iterable

PRODUCTION_RULES: dict[str, tuple[str, ...]] = {
    "core": (
        "include/asset/**",
        "include/base/**",
        "include/container/**",
        "include/contract/**",
        "include/design_pattern/**",
        "include/geometry/**",
        "include/math/**",
        "include/primitive3d/**",
        "include/runtime/**",
        "include/system/**",
        "include/threading/**",
        "include/type/**",
        "include/sparkle_core.hpp",
        "src/asset/**",
        "src/base/**",
        "src/container/**",
        "src/design_pattern/**",
        "src/geometry/**",
        "src/math/**",
        "src/runtime/**",
        "src/primitive3d/**",
        "src/system/**",
        "src/type/**",
    ),
    "network": (
        "include/network/**",
        "src/network/**",
    ),
    "simulation": (
        "include/simulation/**",
        "include/sparkle_simulation.hpp",
        "src/simulation/**",
    ),
    "platform": (
        "include/platform/**",
        "src/platform/**",
    ),
    "gpu": (
        "include/gpu/**",
        "src/gpu/**",
        "resources/shaders/**",
    ),
    "application": (
        "include/application/**",
        "src/application/**",
    ),
    "widget": (
        "include/widget/**",
        "src/widget/**",
        "resources/fonts/**",
        "resources/textures/**",
        "resources/examples/**",
    ),
    "engine_graphics": (
        "include/engine/**",
        "include/sparkle.hpp",
        "include/sparkle_graphics.hpp",
        "src/engine/**",
        "resources/**",
    ),
    "build": (
        ".github/actions/**",
        ".github/workflows/**",
        "CMakeLists.txt",
        "CMakePresets.json",
        "cmake/**",
        "ports/**",
        "tests/CMakeLists.txt",
        "tests/**/CMakeLists.txt",
        "tools/ci/**",
        "tools/resource_builder/**",
        "vcpkg.json",
        "vcpkg-configuration.json",
    ),
}

CORE_TEST_LAYERS = ("core",)
GRAPHICS_TEST_LAYERS = ("gpu", "application", "widget", "engine")

SHARED_GRAPHICS_TEST_RULES: tuple[str, ...] = (
    "tests/Graphics/helpers/**",
    "tests/Graphics/resources/**",
)

# The optional packaged TestLibrary is built from these sources; all graphical
# suites link it, so changes affect packages and every graphical test job.
TEST_LIBRARY_SOURCE_RULES: tuple[str, ...] = (
    "tests/SparkleTestLibrary/includes/**",
    "tests/SparkleTestLibrary/srcs/**",
)

# Files whose owning suite differs from the surrounding directory glob.
EXPLICIT_TEST_LAYERS: dict[str, str] = {
    "tests/Graphics/Unit/type/focus_mode_test.cpp": "application",
    "tests/Graphics/Integration/graphics/opengl/open_gl_test_context_test.cpp": "application",
    "tests/Graphics/Unit/type/public_types_test.cpp": "widget",
    "tests/Graphics/Unit/graphics/texture_resolution_test.cpp": "widget",
    "tests/Graphics/Unit/rendering/draw_font_render_command_test.cpp": "widget",
    "tests/Graphics/Unit/rendering/nine_slice_render_command_test.cpp": "widget",
    "tests/Graphics/Unit/rendering/sprite_render_command_test.cpp": "widget",
    "tests/Graphics/Unit/rendering/text_render_command_test.cpp": "widget",
    "tests/Graphics/Integration/rendering/render_command_integration_test.cpp": "widget",
    "tests/Graphics/Integration/ui/widget/widget_render_integration_test.cpp": "widget",
    "tests/Graphics/Golden/ui/widget/widget_golden_render_test.cpp": "widget",
    "tests/Graphics/Unit/ui/widget/engine_widget_type_test.cpp": "engine",
    "tests/Graphics/Unit/geometry/mesh_buffer_binding_test.cpp": "engine",
    "tests/Graphics/Unit/rendering/camera_uniform_render_command_test.cpp": "engine",
}

TEST_ASSIGNMENT_RULES: dict[str, tuple[str, ...]] = {
    "core": (
        "tests/Core/**",
    ),
    "application": (
        "tests/Graphics/Unit/core/**",
        "tests/Graphics/Unit/input/**",
        "tests/Graphics/Unit/design_pattern/**",
        "tests/Graphics/Integration/core/application/**",
        "tests/Graphics/Native/core/**",
        "tests/SparkleTestLibrary/tests/**",
    ),
    "widget": (
        "tests/Graphics/Unit/ui/**",
    ),
    "gpu": (
        "tests/Graphics/Unit/graphics/**",
        "tests/Graphics/Unit/geometry/**",
        "tests/Graphics/Integration/graphics/opengl/**",
        "tests/Graphics/Unit/rendering/*.cpp",
        "tests/Graphics/Integration/rendering/render_to_framebuffer_command_test.cpp",
    ),
    "engine": (
        "tests/Graphics/Unit/shadow_map/**",
        "tests/Graphics/Unit/rendering/engine/**",
        "tests/Graphics/Unit/voxel/**",
        "tests/Graphics/Integration/rendering/engine/**",
        "tests/Graphics/Integration/model3d/**",
        "tests/Graphics/Integration/ui/widget/engine_widget_*.cpp",
        "tests/Graphics/Golden/collision/**",
        "tests/Graphics/Golden/model3d/**",
        "tests/Graphics/Golden/rendering/**",
        "tests/Graphics/Golden/shadow_map/**",
        "tests/Graphics/Golden/voxel/**",
        "tests/Graphics/Performance/shadow_map/**",
        "tests/Graphics/Showcase/**",
    ),
}

_GLOB_CACHE: dict[str, re.Pattern[str]] = {}


def _glob_to_regex(pattern: str) -> re.Pattern[str]:
    parts = ["^"]
    index = 0
    while index < len(pattern):
        character = pattern[index]
        if character == "*":
            if pattern.startswith("**", index):
                index += 2
                if index < len(pattern) and pattern[index] == "/":
                    index += 1
                    parts.append("(?:.*/)?")
                else:
                    parts.append(".*")
                continue
            parts.append("[^/]*")
        elif character == "?":
            parts.append("[^/]")
        else:
            parts.append(re.escape(character))
        index += 1
    parts.append("$")
    return re.compile("".join(parts))


def matches_any(path: str, patterns: Iterable[str]) -> bool:
    for pattern in patterns:
        compiled = _GLOB_CACHE.get(pattern)
        if compiled is None:
            compiled = _glob_to_regex(pattern)
            _GLOB_CACHE[pattern] = compiled
        if compiled.match(path):
            return True
    return False


def normalize_path(path: str) -> str:
    normalized = path.strip().replace("\\", "/")
    while normalized.startswith("./"):
        normalized = normalized[2:]
    return normalized


@dataclass(frozen=True)
class PathImpact:
    production_layers: frozenset[str]
    test_layers: frozenset[str]
    package_trigger: bool


def classify_path(path: str) -> PathImpact:
    normalized = normalize_path(path)
    production = frozenset(
        layer
        for layer, patterns in PRODUCTION_RULES.items()
        if matches_any(normalized, patterns)
    )

    if matches_any(normalized, TEST_LIBRARY_SOURCE_RULES):
        return PathImpact(
            production,
            frozenset(GRAPHICS_TEST_LAYERS),
            package_trigger=True,
        )
    if matches_any(normalized, SHARED_GRAPHICS_TEST_RULES):
        return PathImpact(production, frozenset(GRAPHICS_TEST_LAYERS), False)
    if normalized in EXPLICIT_TEST_LAYERS:
        return PathImpact(production, frozenset((EXPLICIT_TEST_LAYERS[normalized],)), False)

    for layer, patterns in TEST_ASSIGNMENT_RULES.items():
        if matches_any(normalized, patterns):
            return PathImpact(production, frozenset((layer,)), False)

    # New unclassified Graphics test sources run conservatively until their
    # explicit ownership is added above.
    if normalized.startswith("tests/Graphics/") and normalized.endswith(".cpp"):
        return PathImpact(production, frozenset(GRAPHICS_TEST_LAYERS), False)
    return PathImpact(production, frozenset(), False)


@dataclass(frozen=True)
class Impact:
    packages: bool
    core: bool
    gpu: bool
    application: bool
    widget: bool
    engine: bool
    graphics: bool

    def as_dict(self) -> dict[str, bool]:
        return {
            "packages": self.packages,
            "core": self.core,
            "gpu": self.gpu,
            "application": self.application,
            "widget": self.widget,
            "engine": self.engine,
            "graphics": self.graphics,
        }

    def as_github_outputs(self) -> dict[str, str]:
        return {key: str(value).lower() for key, value in self.as_dict().items()}


def decide(changed_paths: Iterable[str], event_name: str = "push") -> Impact:
    if event_name == "workflow_dispatch":
        return Impact(True, True, True, True, True, True, True)

    production: set[str] = set()
    test_layers: set[str] = set()
    package_trigger = False
    for changed_path in changed_paths:
        path_impact = classify_path(changed_path)
        production.update(path_impact.production_layers)
        test_layers.update(path_impact.test_layers)
        package_trigger = package_trigger or path_impact.package_trigger

    if "build" in production:
        return Impact(True, True, True, True, True, True, True)

    packages = bool(production) or package_trigger
    core_production = bool(production & {"core", "network", "simulation"})
    gpu_production = bool(production & {"core", "platform", "gpu"})
    application_production = "application" in production or gpu_production
    widget_production = "widget" in production or application_production
    engine_production = bool(production & {"engine_graphics", "simulation"}) or widget_production

    core_job = core_production or "core" in test_layers
    gpu_job = gpu_production or "gpu" in test_layers
    application_job = application_production or "application" in test_layers
    widget_job = widget_production or "widget" in test_layers
    engine_job = engine_production or "engine" in test_layers
    graphics_job = gpu_job or application_job or widget_job or engine_job
    return Impact(
        packages=packages,
        core=core_job,
        gpu=gpu_job,
        application=application_job,
        widget=widget_job,
        engine=engine_job,
        graphics=graphics_job,
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--event",
        default="push",
        help="GitHub event name; workflow_dispatch selects every job",
    )
    parser.add_argument(
        "--changed-files",
        type=Path,
        help="File containing one changed repository path per line; reads stdin when omitted",
    )
    parser.add_argument(
        "--format",
        choices=("github", "json"),
        default="github",
        help="Output format for the selected jobs",
    )
    arguments = parser.parse_args(argv)

    if arguments.event == "workflow_dispatch":
        changed_paths: list[str] = []
    elif arguments.changed_files is not None:
        changed_paths = arguments.changed_files.read_text(encoding="utf-8").splitlines()
    else:
        changed_paths = [line for line in sys.stdin.read().splitlines()]

    impact = decide(changed_paths, event_name=arguments.event)
    if arguments.format == "json":
        json.dump(impact.as_dict(), sys.stdout, indent=2, sort_keys=True)
        sys.stdout.write("\n")
    else:
        for key, value in impact.as_github_outputs().items():
            print(f"{key}={value}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
