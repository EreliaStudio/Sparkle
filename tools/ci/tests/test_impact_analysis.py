"""Unit tests for the CI impact analysis path-to-job decisions."""

from __future__ import annotations

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import impact_analysis as impact  # noqa: E402

REPO_ROOT = Path(__file__).resolve().parents[3]


class ImpactDecisionTests(unittest.TestCase):
    def assert_only_jobs(self, changed_paths, **expected):
        decision = impact.decide(changed_paths)
        defaults = {
            "packages": False,
            "core": False,
            "gpu": False,
            "application": False,
            "widget": False,
            "engine": False,
            "graphics": False,
        }
        defaults.update(expected)
        self.assertEqual(decision.as_dict(), defaults)

    def test_widget_test_selects_only_widget_job(self):
        self.assert_only_jobs(
            ["tests/Graphics/Unit/ui/widget/push_button_test.cpp"],
            widget=True,
            graphics=True,
        )

    def test_gpu_application_and_engine_tests_select_their_jobs(self):
        self.assert_only_jobs(
            ["tests/Graphics/Unit/graphics/font_test.cpp"],
            gpu=True,
            graphics=True,
        )
        self.assert_only_jobs(
            ["tests/Graphics/Unit/core/event/event_test.cpp"],
            application=True,
            graphics=True,
        )
        self.assert_only_jobs(
            ["tests/Graphics/Native/core/clipboard_test.cpp"],
            application=True,
            graphics=True,
        )
        self.assert_only_jobs(
            ["tests/Graphics/Unit/rendering/engine/skybox_test.cpp"],
            engine=True,
            graphics=True,
        )

    def test_test_library_tests_select_application_job(self):
        self.assert_only_jobs(
            ["tests/SparkleTestLibrary/tests/image_comparison_test.cpp"],
            application=True,
            graphics=True,
        )

    def test_shared_graphics_test_support_selects_all_graphics_jobs(self):
        self.assert_only_jobs(
            ["tests/Graphics/helpers/main.cpp"],
            gpu=True,
            application=True,
            widget=True,
            engine=True,
            graphics=True,
        )

    def test_test_library_sources_select_packages_and_graphics_jobs(self):
        self.assert_only_jobs(
            ["tests/SparkleTestLibrary/srcs/paths.cpp"],
            packages=True,
            gpu=True,
            application=True,
            widget=True,
            engine=True,
            graphics=True,
        )

    def test_core_test_change_does_not_select_graphics_or_packages(self):
        self.assert_only_jobs(
            ["tests/Core/Unit/container/json/json_reader_test.cpp"],
            core=True,
        )

    def test_production_changes_follow_layer_dependencies(self):
        self.assert_only_jobs(
            ["include/container/pool.hpp"],
            packages=True,
            core=True,
            gpu=True,
            application=True,
            widget=True,
            engine=True,
            graphics=True,
        )
        self.assert_only_jobs(
            ["src/simulation/voxel/mesher.cpp"],
            packages=True,
            core=True,
            engine=True,
            graphics=True,
        )
        self.assert_only_jobs(
            ["src/network/client.cpp"],
            packages=True,
            core=True,
        )
        self.assert_only_jobs(
            ["src/engine/engine.cpp"],
            packages=True,
            engine=True,
            graphics=True,
        )
        self.assert_only_jobs(
            ["src/widget/widget.cpp"],
            packages=True,
            widget=True,
            engine=True,
            graphics=True,
        )

    def test_build_changes_select_everything(self):
        self.assert_only_jobs(
            ["CMakeLists.txt"],
            packages=True,
            core=True,
            gpu=True,
            application=True,
            widget=True,
            engine=True,
            graphics=True,
        )

    def test_unrelated_documentation_does_not_select_jobs(self):
        self.assert_only_jobs(["README.md", "docs/ci-vps-hosting.md"])

    def test_workflow_dispatch_selects_everything(self):
        decision = impact.decide([], event_name="workflow_dispatch")
        self.assertTrue(all(decision.as_dict().values()))

    def test_multiple_test_changes_are_unioned(self):
        self.assert_only_jobs(
            [
                "tests/Graphics/Unit/ui/widget/check_box_test.cpp",
                "tests/Graphics/Unit/graphics/image_test.cpp",
            ],
            gpu=True,
            widget=True,
            graphics=True,
        )


class RepositoryTestOwnershipTests(unittest.TestCase):
    def test_every_graphics_test_source_has_an_explicit_owner(self):
        for source in sorted((REPO_ROOT / "tests/Graphics").rglob("*.cpp")):
            relative = source.relative_to(REPO_ROOT).as_posix()
            path_impact = impact.classify_path(relative)
            if relative.startswith("tests/Graphics/helpers/"):
                expected = frozenset(impact.GRAPHICS_TEST_LAYERS)
                self.assertEqual(path_impact.test_layers, expected, relative)
            else:
                self.assertEqual(
                    len(path_impact.test_layers),
                    1,
                    f"{relative} is unclassified; add explicit ownership to impact_analysis.py",
                )

    def test_every_core_and_test_library_source_has_its_suite(self):
        for source in sorted((REPO_ROOT / "tests/Core").rglob("*.cpp")):
            relative = source.relative_to(REPO_ROOT).as_posix()
            path_impact = impact.classify_path(relative)
            self.assertEqual(path_impact.test_layers, frozenset({"core"}), relative)
            self.assertFalse(path_impact.package_trigger, relative)
        for source in sorted((REPO_ROOT / "tests/SparkleTestLibrary/tests").rglob("*.cpp")):
            relative = source.relative_to(REPO_ROOT).as_posix()
            path_impact = impact.classify_path(relative)
            self.assertEqual(path_impact.test_layers, frozenset({"application"}), relative)
            self.assertFalse(path_impact.package_trigger, relative)


if __name__ == "__main__":
    unittest.main()
