"""Unit tests for the Sparkle CI planning components."""

import contextlib
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

import ci.cli as cli
import vcpkg_consumer
import vcpkg_port
from ci.github import emit_github
from ci.graph import (
    Module,
    ModuleFile,
    ModuleGraph,
    TestSuite,
    find_cycles,
    parse_graph,
    validate_source_ownership,
)
from ci.impact import classify_changed_path, compute_impact_plan
from ci.stages import generate_plan
from ci.workflow import render_workflow


def build_graph() -> ModuleGraph:
    modules = {
        "sparkle_core_base": Module(
            target="sparkle_core_base",
            kind="static",
            graphics=False,
            dependencies=(),
        ),
        "sparkle_core_interface": Module(
            target="sparkle_core_interface",
            kind="interface",
            graphics=False,
            dependencies=("sparkle_core_base",),
        ),
        "sparkle_gpu_leaf": Module(
            target="sparkle_gpu_leaf",
            kind="static",
            graphics=True,
            dependencies=("sparkle_core_interface",),
        ),
        "sparkle_ui_style": Module(
            target="sparkle_ui_style",
            kind="static",
            graphics=True,
            dependencies=("sparkle_gpu_leaf",),
        ),
        "sparkle_resources_gpu": Module(
            target="sparkle_resources_gpu",
            kind="static",
            graphics=True,
            dependencies=("sparkle_core_base",),
        ),
    }
    files = {
        "include/core/base.hpp": ModuleFile("sparkle_core_base", "header"),
        "include/core/private.hpp": ModuleFile("sparkle_core_base", "header", False),
        "src/core/base.cpp": ModuleFile("sparkle_core_base", "source"),
        "src/core/interface.cpp": ModuleFile("sparkle_core_interface", "source"),
        "src/gpu/leaf.cpp": ModuleFile("sparkle_gpu_leaf", "source"),
        "src/ui/style.cpp": ModuleFile("sparkle_ui_style", "source"),
        "resources/shaders/test.glsl": ModuleFile("sparkle_resources_gpu", "resource"),
    }
    test_files = {
        "src/core/base/tests/base_test.cpp": "module-core-base",
    }
    tests = [
        TestSuite(
            target="sparkle_tests_core_base",
            label="module-core-base",
            owner_module="sparkle_core_base",
            dependencies=("sparkle_core_base",),
        ),
        TestSuite(
            target="sparkle_tests_gpu_leaf",
            label="module-gpu-leaf",
            owner_module="sparkle_gpu_leaf",
            dependencies=("sparkle_gpu_leaf",),
        ),
        TestSuite(
            target="sparkle_tests_ui_style",
            label="module-ui-style",
            owner_module="sparkle_ui_style",
            dependencies=("sparkle_ui_style",),
        ),
        TestSuite(
            target="sparkle_tests_public_types",
            label="module-public-types",
            owner_module="",
            dependencies=("sparkle_ui_style",),
        ),
    ]
    return ModuleGraph(modules=modules, tests=tests, files=files, test_files=test_files)


def parse_github_outputs(content: str) -> dict[str, str]:
    outputs = {}
    pattern = re.compile(r"(\w+)<<(__SPARKLE_[A-Z0-9_]+__)\n(.*?)\n\2", re.S)
    for match in pattern.finditer(content):
        outputs[match.group(1)] = match.group(3)
    return outputs


class GraphTests(unittest.TestCase):
    def test_parse_graph_reads_explicit_test_owner(self):
        with tempfile.TemporaryDirectory() as directory:
            graph_path = Path(directory) / "graph.tsv"
            graph_path.write_text(
                "\n".join(
                    [
                        "MODULE\tsparkle_core_base\tstatic\tOFF\t",
                        "TEST\tsparkle_tests_core_base\tmodule-core-base\tsparkle_core_base\tsparkle_core_base",
                        "SOURCE\tsrc/core/base.cpp\tsparkle_core_base",
                        "TEST_SOURCE\tsrc/core/base/tests/base_test.cpp\tmodule-core-base",
                    ]
                )
                + "\n",
                encoding="utf-8",
            )
            graph = parse_graph(graph_path)
        self.assertEqual(graph.tests[0].owner_module, "sparkle_core_base")
        self.assertEqual(graph.files["src/core/base.cpp"].module, "sparkle_core_base")
        self.assertEqual(graph.files["src/core/base.cpp"].kind, "source")
        self.assertEqual(graph.test_files["src/core/base/tests/base_test.cpp"], "module-core-base")

    def test_find_cycles_detects_mutual_and_self_cycles(self):
        graph = ModuleGraph(
            modules={
                "sparkle_a": Module("sparkle_a", "static", False, ("sparkle_b",)),
                "sparkle_b": Module("sparkle_b", "static", False, ("sparkle_a",)),
                "sparkle_self": Module("sparkle_self", "static", False, ("sparkle_self",)),
            },
            tests=[],
            files={},
            test_files={},
        )
        cycles = find_cycles(graph, include_graphics=False)
        self.assertIn(["sparkle_a", "sparkle_b"], cycles)
        self.assertIn(["sparkle_self"], cycles)

    def test_validate_ownership_requires_headers_and_resources(self):
        graph = build_graph()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for relative in (*graph.files, *graph.test_files):
                file_path = root / relative
                file_path.parent.mkdir(parents=True, exist_ok=True)
                file_path.write_text("", encoding="utf-8")
            validate_source_ownership(graph, root)
            extra_header = root / "include" / "core" / "extra.hpp"
            extra_header.write_text("", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Public header include/core/extra.hpp"):
                validate_source_ownership(graph, root)
            extra_header.unlink()
            extra_resource = root / "resources" / "extra.txt"
            extra_resource.write_text("", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Resource resources/extra.txt"):
                validate_source_ownership(graph, root)

    def test_parse_graph_reads_layers_visibility_and_support_files(self):
        with tempfile.TemporaryDirectory() as directory:
            graph_path = Path(directory) / "graph.tsv"
            graph_path.write_text(
                "\n".join(
                    [
                        "MODULE\tsparkle_core_base\tstatic\tOFF\t\tcore",
                        "TEST\tsparkle_tests_core_base\tmodule-core-base\tsparkle_core_base\tsparkle_core_base\tcore",
                        "TEST\tsparkle_tests_other\tmodule-other\tsparkle_core_base\tsparkle_core_base\tcore",
                        "HEADER\tinclude/core/private.hpp\tsparkle_core_base\tprivate",
                        "TEST_SOURCE\ttests/common/main.cpp\tmodule-core-base",
                        "TEST_SOURCE\ttests/common/main.cpp\tmodule-other",
                    ]
                )
                + "\n",
                encoding="utf-8",
            )
            graph = parse_graph(graph_path)
        self.assertEqual(graph.modules["sparkle_core_base"].layer, "core")
        self.assertEqual(graph.tests[0].layer, "core")
        self.assertFalse(graph.files["include/core/private.hpp"].public)
        self.assertEqual(
            graph.test_support_files["tests/common/main.cpp"],
            ("module-core-base", "module-other"),
        )

    def test_validate_ownership_rejects_unknown_test_owner(self):
        graph = build_graph()
        graph.tests[0] = TestSuite(
            target=graph.tests[0].target,
            label=graph.tests[0].label,
            owner_module="sparkle_missing",
            dependencies=graph.tests[0].dependencies,
        )
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for relative in (*graph.files, *graph.test_files):
                file_path = root / relative
                file_path.parent.mkdir(parents=True, exist_ok=True)
                file_path.write_text("", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "unknown owner module sparkle_missing"):
                validate_source_ownership(graph, root)


class StagePlanTests(unittest.TestCase):
    def test_generated_plan_contains_owner_and_variants(self):
        plan = generate_plan(build_graph())
        self.assertEqual(set(plan["variants"]), {"graphics", "no-gpu"})
        self.assertEqual(
            plan["tests"]["sparkle_tests_core_base"]["owner_module"],
            "sparkle_core_base",
        )
        self.assertEqual(plan["schema"], 3)
        self.assertEqual(
            plan["files"]["include/core/base.hpp"],
            {"module": "sparkle_core_base", "kind": "header"},
        )
        graphics_tests = [
            test["label"]
            for stage in plan["variants"]["graphics"]["stages"]
            for test in stage["tests"]
        ]
        self.assertEqual(
            set(graphics_tests),
            {
                "module-core-base",
                "module-gpu-leaf",
                "module-ui-style",
                "module-public-types",
            },
        )
        no_gpu_tests = [
            test["label"]
            for stage in plan["variants"]["no-gpu"]["stages"]
            for test in stage["tests"]
        ]
        self.assertEqual(no_gpu_tests, ["module-core-base"])

    def test_interface_modules_are_in_test_closures(self):
        plan = generate_plan(build_graph())
        entries = {
            test["label"]: test
            for stage in plan["variants"]["graphics"]["stages"]
            for test in stage["tests"]
        }
        self.assertIn("sparkle_core_interface", entries["module-gpu-leaf"]["modules"])

    def test_generated_plan_preserves_layers_and_visibility(self):
        graph = build_graph()
        graph.modules["sparkle_resources_gpu"] = Module(
            target="sparkle_resources_gpu",
            kind="static",
            graphics=True,
            dependencies=("sparkle_core_base",),
            layer="gpu",
        )
        plan = generate_plan(graph)
        self.assertEqual(plan["modules"]["sparkle_resources_gpu"]["layer"], "gpu")
        self.assertNotIn("public", plan["files"]["include/core/base.hpp"])
        self.assertIs(plan["files"]["include/core/private.hpp"]["public"], False)


class ImpactTests(unittest.TestCase):
    def setUp(self):
        self.plan = generate_plan(build_graph())

    def test_source_change_selects_own_and_dependent_tests(self):
        impacted = compute_impact_plan(self.plan, ["src/core/base.cpp"])
        graphics = impacted["variants"]["graphics"]
        selected = {
            test["label"]
            for stage in graphics["stages"]
            for test in stage["tests"]
        }
        self.assertEqual(
            selected,
            {
                "module-core-base",
                "module-gpu-leaf",
                "module-ui-style",
                "module-public-types",
            },
        )
        self.assertTrue(impacted["package_needed"])
        self.assertTrue(impacted["plan_validation_needed"])

    def test_documentation_only_change_does_no_work(self):
        impacted = compute_impact_plan(self.plan, ["README.md", "LICENSE"])
        self.assertFalse(impacted["package_needed"])
        self.assertFalse(impacted["plan_validation_needed"])
        for variant in impacted["variants"].values():
            self.assertTrue(
                all(
                    not stage["build_modules"]
                    and not stage["tests"]
                    and not stage["extra_build_targets"]
                    for stage in variant["stages"]
                )
            )

    def test_test_only_change_runs_tests_without_packages(self):
        impacted = compute_impact_plan(
            self.plan,
            ["src/core/base/tests/base_test.cpp"],
        )
        selected = {
            test["label"]
            for stage in impacted["variants"]["graphics"]["stages"]
            for test in stage["tests"]
        }
        self.assertEqual(selected, {"module-core-base"})
        self.assertFalse(impacted["package_needed"])
        self.assertTrue(impacted["plan_validation_needed"])

    def test_unknown_path_falls_back_to_full_validation(self):
        modules, labels, is_public, is_full = classify_changed_path(
            "src/kernel/window/win32/window.cpp",
            self.plan,
        )
        self.assertEqual(modules, set())
        self.assertEqual(labels, set())
        self.assertFalse(is_public)
        self.assertTrue(is_full)

    def test_public_header_adds_public_header_check(self):
        impacted = compute_impact_plan(self.plan, ["include/core/base.hpp"])
        extra_targets = [
            target
            for stage in impacted["variants"]["graphics"]["stages"]
            for target in stage["extra_build_targets"]
        ]
        self.assertEqual(extra_targets, ["SparklePublicHeaderChecks"])

    def test_private_header_does_not_add_public_header_check(self):
        impacted = compute_impact_plan(self.plan, ["include/core/private.hpp"])
        extra_targets = [
            target
            for stage in impacted["variants"]["graphics"]["stages"]
            for target in stage["extra_build_targets"]
        ]
        self.assertEqual(extra_targets, [])
        self.assertTrue(impacted["package_needed"])

    def test_public_header_without_selected_tests_still_checks_headers(self):
        graph = ModuleGraph(
            modules={
                "sparkle_core_interface": Module(
                    "sparkle_core_interface", "interface", False, (), "core"
                ),
                "sparkle_gpu_interface": Module(
                    "sparkle_gpu_interface", "interface", True, (), "gpu"
                ),
            },
            tests=[],
            files={
                "include/core/api.hpp": ModuleFile("sparkle_core_interface", "header"),
                "include/gpu/api.hpp": ModuleFile("sparkle_gpu_interface", "header"),
            },
            test_files={},
        )
        plan = generate_plan(graph)
        affected = compute_impact_plan(plan, ["include/core/api.hpp"])
        self.assertEqual(
            [
                target
                for stage in affected["variants"]["graphics"]["stages"]
                for target in stage["extra_build_targets"]
            ],
            ["SparklePublicHeaderChecks"],
        )
        self.assertEqual(
            [
                target
                for stage in affected["variants"]["no-gpu"]["stages"]
                for target in stage["extra_build_targets"]
            ],
            ["SparklePublicHeaderChecks"],
        )
        self.assertTrue(affected["package_needed"])
        graphics_only = compute_impact_plan(plan, ["include/gpu/api.hpp"])
        self.assertEqual(
            [
                target
                for stage in graphics_only["variants"]["no-gpu"]["stages"]
                for target in stage["extra_build_targets"]
            ],
            [],
        )


class OutputTests(unittest.TestCase):
    def test_emit_github_outputs_for_documentation_change(self):
        plan = generate_plan(build_graph())
        impacted = compute_impact_plan(plan, ["README.md"])
        outputs = parse_github_outputs(emit_github(impacted))
        self.assertEqual(outputs["package_needed"], "false")
        self.assertEqual(outputs["plan_validation_needed"], "false")
        self.assertEqual(json.loads(outputs["build_0"]), {"include": []})

    def test_emit_github_outputs_for_full_validation(self):
        plan = generate_plan(build_graph())
        impacted = compute_impact_plan(plan, ["CMakeLists.txt"])
        outputs = parse_github_outputs(emit_github(impacted))
        self.assertEqual(outputs["package_needed"], "true")
        self.assertEqual(outputs["plan_validation_needed"], "true")
        self.assertNotEqual(json.loads(outputs["build_0"]), {"include": []})

    def test_rendered_workflow_is_complete_and_deterministic(self):
        plan = generate_plan(build_graph())
        workflow = render_workflow(plan)
        self.assertEqual(workflow, render_workflow(plan))
        self.assertNotIn("@@", workflow)
        self.assertIn("build-stage-0:", workflow)
        self.assertIn("test-stage-2:", workflow)
        self.assertIn("needs.validate-plan.result == 'success'", workflow)
        self.assertIn("Run CI planning unit tests", workflow)
        self.assertNotIn("build-stage-3:", workflow)


class CliTests(unittest.TestCase):
    def _write_graph(self, directory: Path) -> Path:
        graph_path = directory / "graph.tsv"
        graph_path.write_text(
            "\n".join(
                [
                    "MODULE\tsparkle_core_base\tstatic\tOFF\t",
                    "TEST\tsparkle_tests_core_base\tmodule-core-base\tsparkle_core_base\tsparkle::core::base",
                    "SOURCE\tsrc/core/base.cpp\tsparkle_core_base",
                    "HEADER\tinclude/core/base.hpp\tsparkle_core_base",
                    "TEST_SOURCE\tsrc/core/base/tests/base_test.cpp\tmodule-core-base",
                ]
            )
            + "\n",
            encoding="utf-8",
        )
        return graph_path

    def test_generate_verify_and_stale_plan_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            graph_path = self._write_graph(root)
            plan_path = root / "plan.json"
            workflow_path = root / "workflow.yml"
            with mock.patch("ci.cli.validate_source_ownership"):
                self.assertEqual(
                    cli.main(["generate", str(graph_path), str(plan_path), str(workflow_path)]),
                    0,
                )
                self.assertEqual(
                    cli.main(["verify", str(graph_path), str(plan_path), str(workflow_path)]),
                    0,
                )
                plan = json.loads(plan_path.read_text(encoding="utf-8"))
                plan["schema"] = 0
                plan_path.write_text(json.dumps(plan), encoding="utf-8")
                with contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(
                        cli.main(["verify", str(graph_path), str(plan_path), str(workflow_path)]),
                        1,
                    )

    def test_verify_detects_modified_workflow(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            graph_path = self._write_graph(root)
            plan_path = root / "plan.json"
            workflow_path = root / "workflow.yml"
            with mock.patch("ci.cli.validate_source_ownership"):
                self.assertEqual(
                    cli.main(["generate", str(graph_path), str(plan_path), str(workflow_path)]),
                    0,
                )
                workflow_path.write_text(
                    workflow_path.read_text(encoding="utf-8") + "# manual edit\n",
                    encoding="utf-8",
                )
                with contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(
                        cli.main(["verify", str(graph_path), str(plan_path), str(workflow_path)]),
                        1,
                    )

    def test_emit_github_writes_delimited_outputs(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            graph_path = self._write_graph(root)
            plan_path = root / "plan.json"
            workflow_path = root / "workflow.yml"
            with mock.patch("ci.cli.validate_source_ownership"):
                self.assertEqual(
                    cli.main(["generate", str(graph_path), str(plan_path), str(workflow_path)]),
                    0,
                )
            stdout = io.StringIO()
            with contextlib.redirect_stdout(stdout):
                self.assertEqual(
                    cli.main(["emit-github", "--plan", str(plan_path)]),
                    0,
                )
            outputs = parse_github_outputs(stdout.getvalue())
            self.assertEqual(outputs["package_needed"], "true")
            self.assertEqual(outputs["plan_validation_needed"], "true")
            self.assertIn("build_0", outputs)



class VcpkgToolingTests(unittest.TestCase):
    def test_variant_features(self):
        self.assertIsNone(vcpkg_consumer.VARIANT_FEATURES["default"])
        self.assertEqual(vcpkg_consumer.VARIANT_FEATURES["graphics"], "graphics")
        self.assertEqual(vcpkg_consumer.VARIANT_FEATURES["test-library"], "test-library")

    def test_consumer_dependency_shape(self):
        self.assertEqual(
            vcpkg_consumer.dependency(None),
            {"name": "erelia-sparkle", "default-features": False},
        )
        self.assertEqual(
            vcpkg_consumer.dependency("graphics"),
            {
                "name": "erelia-sparkle",
                "default-features": False,
                "features": ["graphics"],
            },
        )

    def test_render_port_uses_version_and_ref(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            repo = root / "repo"
            repo.mkdir()
            (repo / "vcpkg.json").write_text(
                json.dumps({"name": "sparkle", "version": "1.2.3"}),
                encoding="utf-8",
            )
            output = root / "port"
            ref = "abcdef1234567890abcdef1234567890abcdef12"
            version = vcpkg_port.render_port(
                repo=repo,
                ref=ref,
                output=output,
                sha512="0" * 128,
            )
            self.assertEqual(version, "1.2.3-gabcdef123456")
            self.assertTrue((output / "portfile.cmake").is_file())
            self.assertTrue((output / "vcpkg.json").is_file())
            self.assertTrue((output / "usage").is_file())
            portfile = (output / "portfile.cmake").read_text(encoding="utf-8")
            self.assertIn(f"REF {ref}", portfile)
            self.assertIn(f"SHA512 {'0' * 128}", portfile)
            self.assertIn("HEAD_REF main", portfile)
            manifest = json.loads((output / "vcpkg.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["version"], version)

if __name__ == "__main__":
    unittest.main()
