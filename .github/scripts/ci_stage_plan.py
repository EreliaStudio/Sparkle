#!/usr/bin/env python3
"""Compute and emit the dependency-stage CI plan for Sparkle modules."""

import argparse
import json
import re
import sys
from collections import defaultdict
from functools import lru_cache
from pathlib import Path


VARIANTS = [
    {"key": "graphics", "name": "linux", "os": "ubuntu-24.04", "preset": "testReleaseLinux", "graphics": True},
    {"key": "graphics", "name": "windows", "os": "windows-2022", "preset": "testRelease", "graphics": True},
    {"key": "no-gpu", "name": "linux-no-gpu", "os": "ubuntu-24.04", "preset": "testReleaseLinuxNoGpu", "graphics": False},
    {"key": "no-gpu", "name": "windows-no-gpu", "os": "windows-2022", "preset": "testReleaseNoGpu", "graphics": False},
]

SUPPORT_LABEL_PREFIXES = ("module-public-", "module-test-")
PUBLIC_HEADER_TARGET = "SparklePublicHeaderChecks"
GITHUB_STAGE_COUNT = 14

REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
DOCUMENTATION_FILES = {"LICENSE", "THIRD_PARTY_NOTICES.md", ".gitignore", ".clang-format"}


def is_documentation_path(path: str) -> bool:
    return path.endswith(".md") or path in DOCUMENTATION_FILES


def parse_graph(path: Path):
    modules = {}
    tests = []
    files = {}
    test_files = {}
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        if not raw_line:
            continue
        parts = raw_line.split("\t")
        if parts[0] == "MODULE":
            _, target, kind, graphics, dependencies = parts[:5]
            modules[target] = {
                "kind": kind,
                "graphics": graphics.upper() in ("ON", "TRUE", "1"),
                "deps": dependencies.split(),
            }
        elif parts[0] == "TEST":
            _, target, label, dependencies = parts[:4]
            tests.append({"target": target, "label": label, "deps": dependencies.split()})
        elif parts[0] in ("SOURCE", "HEADER", "RESOURCE"):
            _, file_path, target = parts[:3]
            if file_path in files and files[file_path] != target:
                raise ValueError(f"File {file_path} is assigned to multiple modules")
            files[file_path] = target
        elif parts[0] == "TEST_SOURCE":
            _, file_path, label = parts[:3]
            if file_path in test_files and test_files[file_path] != label:
                raise ValueError(f"Test file {file_path} is assigned to multiple test suites")
            test_files[file_path] = label
    return modules, tests, files, test_files


def find_module_cycles(modules, include_graphics: bool):
    included = {
        name for name, info in modules.items()
        if include_graphics or not info["graphics"]
    }
    graph = {
        name: sorted({
            dependency for raw in modules[name]["deps"]
            if (dependency := normalize_dep(raw)) in included
        })
        for name in included
    }
    index = {}
    low = {}
    stack = []
    on_stack = set()
    components = []
    counter = 0

    def visit(node):
        nonlocal counter
        index[node] = low[node] = counter
        counter += 1
        stack.append(node)
        on_stack.add(node)
        for dependency in graph[node]:
            if dependency not in index:
                visit(dependency)
                low[node] = min(low[node], low[dependency])
            elif dependency in on_stack:
                low[node] = min(low[node], index[dependency])
        if low[node] == index[node]:
            component = []
            while True:
                current = stack.pop()
                on_stack.remove(current)
                component.append(current)
                if current == node:
                    break
            if len(component) > 1 or node in graph[node]:
                components.append(sorted(component))

    for node in sorted(graph):
        if node not in index:
            visit(node)
    return components


def validate_source_ownership(files, test_files, modules, tests):
    for file_path, target in sorted(files.items()):
        if target not in modules:
            raise ValueError(
                f"CI tree assigns {file_path} to unknown module {target}"
            )
        if not (REPOSITORY_ROOT / file_path).is_file():
            raise ValueError(
                f"CI tree references missing file {file_path}"
            )
    labels = {test["label"] for test in tests}
    for file_path, label in sorted(test_files.items()):
        if label not in labels:
            raise ValueError(
                f"CI tree assigns test file {file_path} to unknown suite {label}"
            )
        if not (REPOSITORY_ROOT / file_path).is_file():
            raise ValueError(
                f"CI tree references missing test file {file_path}"
            )
    umbrellas = {
        "include/sparkle.hpp",
        "include/sparkle_core.hpp",
        "include/sparkle_graphics.hpp",
        "include/sparkle_no_gpu.hpp",
        "include/sparkle_simulation.hpp",
    }
    for header in sorted((REPOSITORY_ROOT / "include").rglob("*.hpp")):
        relative = header.relative_to(REPOSITORY_ROOT).as_posix()
        if relative not in umbrellas and relative not in files:
            raise ValueError(
                f"Public header {relative} is not declared by any module CMakeLists"
            )
    for resource in sorted((REPOSITORY_ROOT / "resources").rglob("*")):
        if not resource.is_file():
            continue
        relative = resource.relative_to(REPOSITORY_ROOT).as_posix()
        if relative not in files:
            raise ValueError(
                f"Resource {relative} is not declared by any sparkle_add_resource call"
            )


def validate_workflow(plan: dict):
    max_stages = max(len(variant["stages"]) for variant in plan["variants"].values())
    if max_stages != GITHUB_STAGE_COUNT:
        raise ValueError(
            f"CI stage plan has {max_stages} stages, expected GITHUB_STAGE_COUNT={GITHUB_STAGE_COUNT}"
        )
    workflow_path = REPOSITORY_ROOT / ".github" / "workflows" / "ci-validation.yml"
    if not workflow_path.exists():
        raise ValueError(f"CI workflow is missing: {workflow_path}")
    workflow = workflow_path.read_text(encoding="utf-8")
    plan_job_match = re.search(
        r"(?ms)^  plan:\n(.*?)(?=^  [A-Za-z0-9_-]+:\n|\Z)",
        workflow,
    )
    if plan_job_match is None:
        raise ValueError("CI workflow does not declare the plan job")
    plan_job = plan_job_match.group(1)
    configure_command = "cmake --preset testReleaseLinux"
    verify_command = "ci_stage_plan.py verify"
    matrix_command = "ci_stage_plan.py emit-github"
    for command in (configure_command, verify_command, matrix_command):
        if command not in plan_job:
            raise ValueError(f"CI plan job does not run required command: {command}")
    if plan_job.index(configure_command) > plan_job.index(verify_command):
        raise ValueError("CI plan job must configure CMake before verifying the stage plan")
    if plan_job.index(verify_command) > plan_job.index(matrix_command):
        raise ValueError("CI plan job must verify the stage plan before emitting matrices")
    for stage in range(GITHUB_STAGE_COUNT):
        for token in (
            f"build_{stage}:",
            f"test_{stage}:",
            f"build_needed_{stage}:",
            f"test_needed_{stage}:",
            f"build-stage-{stage}:",
            f"test-stage-{stage}:",
        ):
            if token not in workflow:
                raise ValueError(
                    f"CI workflow does not declare {token} for stage {stage}"
                )


def normalize_dep(dependency: str) -> str:
    if dependency.startswith("sparkle::"):
        suffix = dependency[len("sparkle::") :].replace("::", "_").replace("-", "_")
        return "sparkle_" + suffix
    return dependency


def build_variant(modules, tests, include_graphics: bool):
    included = {
        name: info
        for name, info in modules.items()
        if include_graphics or not info["graphics"]
    }
    static_modules = {name for name, info in included.items() if info["kind"] == "static"}
    interface_modules = {name for name, info in included.items() if info["kind"] == "interface"}
    direct_dependencies = {
        name: sorted({
            dependency for raw in info["deps"]
            if (dependency := normalize_dep(raw)) in included
        })
        for name, info in included.items()
    }

    @lru_cache(None)
    def resolve(target: str, visiting=frozenset()):
        result = set()
        info = included.get(target)
        if info is None:
            return result
        for raw_dependency in info["deps"]:
            dependency = normalize_dep(raw_dependency)
            if dependency in interface_modules:
                if dependency in visiting:
                    continue
                result |= resolve(dependency, visiting | {target})
            elif dependency in static_modules:
                result.add(dependency)
        return result

    dependencies = {module: resolve(module) for module in static_modules}

    def expand_modules(seeds):
        seen = set(seeds)
        stack = list(seeds)
        while stack:
            module = stack.pop()
            for dependency in direct_dependencies.get(module, ()):
                if dependency not in seen:
                    seen.add(dependency)
                    stack.append(dependency)
        return seen

    index = {}
    low = {}
    stack = []
    on_stack = set()
    sccs = []
    counter = 0

    def strong_connect(module):
        nonlocal counter
        index[module] = counter
        low[module] = counter
        counter += 1
        stack.append(module)
        on_stack.add(module)
        for dependency in sorted(dependencies[module]):
            if dependency not in index:
                strong_connect(dependency)
                low[module] = min(low[module], low[dependency])
            elif dependency in on_stack:
                low[module] = min(low[module], index[dependency])
        if low[module] == index[module]:
            component = []
            while True:
                current = stack.pop()
                on_stack.remove(current)
                component.append(current)
                if current == module:
                    break
            sccs.append(sorted(component))

    for module in sorted(static_modules):
        if module not in index:
            strong_connect(module)

    component_of = {module: component for component, group in enumerate(sccs) for module in group}
    component_dependencies = defaultdict(set)
    for module in static_modules:
        for dependency in dependencies[module]:
            if component_of[module] != component_of[dependency]:
                component_dependencies[component_of[module]].add(component_of[dependency])

    @lru_cache(None)
    def component_level(component):
        if not component_dependencies[component]:
            return 0
        return 1 + max(component_level(dep) for dep in component_dependencies[component])

    module_level = {module: component_level(component_of[module]) for module in static_modules}
    build_by_stage = defaultdict(list)
    for module in sorted(static_modules):
        build_by_stage[module_level[module]].append(module)

    tests_by_stage = defaultdict(list)
    support_tests = []
    for test in tests:
        label = test["label"]
        is_support = label.startswith(SUPPORT_LABEL_PREFIXES)
        if is_support:
            if not include_graphics:
                continue
        else:
            if not label.startswith("module-"):
                continue
            module_target = "sparkle_" + label[len("module-") :].replace("-", "_")
            if module_target not in included:
                continue
        direct_modules = {
            dependency for raw_dependency in test["deps"]
            if (dependency := normalize_dep(raw_dependency)) in included
        }
        closure = expand_modules(direct_modules)
        static_closure = closure & static_modules
        entry = {"target": test["target"], "label": label, "modules": sorted(closure)}
        if is_support:
            support_tests.append(entry)
        else:
            level = max((module_level[module] for module in static_closure), default=0)
            tests_by_stage[level].append(entry)

    stage_count = max(build_by_stage.keys(), default=-1) + 1
    if tests_by_stage:
        stage_count = max(stage_count, max(tests_by_stage.keys()) + 1)
    if stage_count == 0:
        stage_count = 1

    if include_graphics:
        tests_by_stage[stage_count - 1].extend(sorted(support_tests, key=lambda item: item["target"]))

    stages = []
    for stage in range(stage_count):
        stages.append(
            {
                "stage": stage,
                "build_modules": sorted(build_by_stage[stage]),
                "tests": sorted(tests_by_stage[stage], key=lambda item: item["target"]),
                "extra_build_targets": [PUBLIC_HEADER_TARGET] if stage == stage_count - 1 else [],
            }
        )
    return {"stages": stages}


def generate_plan(modules, tests, files, test_files):
    for include_graphics in (True, False):
        cycles = find_module_cycles(modules, include_graphics)
        if cycles:
            raise ValueError(
                "CMake module dependency cycles are not allowed: "
                + "; ".join(" -> ".join(cycle) for cycle in cycles)
            )
    module_tree = {}
    files_by_module = defaultdict(list)
    for file_path, target in sorted(files.items()):
        files_by_module[target].append(file_path)
    for target, info in sorted(modules.items()):
        dependencies = sorted({
            dependency for raw in info["deps"]
            if (dependency := normalize_dep(raw)) in modules
        })
        module_tree[target] = {
            "kind": info["kind"],
            "graphics": info["graphics"],
            "dependencies": dependencies,
            "files": sorted(files_by_module.get(target, [])),
        }
    tests_by_target = {}
    files_by_test_target = defaultdict(list)
    for file_path, label in sorted(test_files.items()):
        files_by_test_target[label].append(file_path)
    for test in sorted(tests, key=lambda item: item["target"]):
        tests_by_target[test["target"]] = {
            "label": test["label"],
            "dependencies": sorted({
                dependency for raw in test["deps"]
                if (dependency := normalize_dep(raw)) in modules
            }),
            "files": sorted(files_by_test_target.get(test["label"], [])),
        }
    plan = {
        "schema": 2,
        "modules": module_tree,
        "tests": tests_by_target,
        "files": dict(sorted(files.items())),
        "test_files": dict(sorted(test_files.items())),
        "variants": {
            "graphics": build_variant(modules, tests, True),
            "no-gpu": build_variant(modules, tests, False),
        },
    }
    max_stages = max(len(variant["stages"]) for variant in plan["variants"].values())
    if max_stages != GITHUB_STAGE_COUNT:
        raise ValueError(
            f"CI stage plan has {max_stages} stages, expected GITHUB_STAGE_COUNT={GITHUB_STAGE_COUNT}"
        )
    return plan


def module_label(module: str) -> str:
    if not module.startswith("sparkle_"):
        return ""
    return "module-" + module[len("sparkle_") :].replace("_", "-")


def classify_changed_path(path: str, plan=None):
    path = path.strip().replace("\\", "/")
    if not path:
        return set(), set(), False, False
    if plan is not None:
        if path in plan.get("test_files", {}):
            return set(), {plan["test_files"][path]}, False, False
        module = plan.get("files", {}).get(path)
        if module is not None:
            return {module}, set(), path.startswith("include/"), False
    if path in {"CMakeLists.txt", "CMakePresets.json", "vcpkg.json"} or path.startswith(
        ("cmake/", "tools/", ".github/")
    ):
        return set(), set(), False, True
    if is_documentation_path(path):
        return set(), set(), False, False
    if path.startswith("tests/"):
        if path.startswith("tests/support/public-types/"):
            return set(), {"module-public-types"}, False, False
        if path.startswith("tests/support/test-library/"):
            return set(), {"module-test-library"}, False, False
        return set(), set(), False, True
    if path.startswith("resources/"):
        return set(), set(), False, True
    if path.startswith("src/"):
        if path.endswith("CMakeLists.txt"):
            return set(), set(), False, True
        module_test = re.match(r"^src/(core|kernel|engine|application|gpu|ui)/([^/]+)/tests/", path)
        if module_test:
            layer, module = module_test.groups()
            return set(), {f"module-{layer}-{module.replace('_', '-')}"}, False, False
        module_source = re.match(r"^src/(core|kernel|engine|application|gpu|ui)/([^/]+)/", path)
        if module_source and plan is not None:
            layer, module = module_source.groups()
            module_target = f"sparkle_{layer}_{module}"
            if module_target in plan.get("modules", {}):
                return {module_target}, set(), False, False
        return set(), set(), False, True
    if path.startswith("include/"):
        return set(), set(), False, True
    return set(), set(), False, True


def compute_impact_plan(plan, changed_paths):
    changed_modules = set()
    changed_test_labels = set()
    public_header_changed = False
    full_validation = False
    for path in changed_paths:
        modules, labels, is_public_header, is_full = classify_changed_path(path, plan)
        changed_modules |= modules
        changed_test_labels |= labels
        public_header_changed = public_header_changed or is_public_header
        full_validation = full_validation or is_full
    package_needed = full_validation or bool(changed_modules)
    if full_validation:
        return {**plan, "package_needed": True}

    impacted = {
        "schema": plan.get("schema", 1),
        "package_needed": package_needed,
        "variants": {},
    }
    for variant_key, variant_plan in plan["variants"].items():
        stages = variant_plan["stages"]
        tests = [
            (stage["stage"], test)
            for stage in stages
            for test in stage["tests"]
        ]
        by_label = {test["label"]: (stage_index, test) for stage_index, test in tests}
        selected_labels = {label for label in changed_test_labels if label in by_label}
        for module in changed_modules:
            own_label = module_label(module)
            if own_label in by_label:
                selected_labels.add(own_label)
            for _, test in tests:
                if module in test.get("modules", []):
                    selected_labels.add(test["label"])

        static_modules = {module for stage in stages for module in stage["build_modules"]}
        needed_modules = set()
        for label in selected_labels:
            needed_modules.update(by_label[label][1].get("modules", []))
        needed_modules.update(module for module in changed_modules if module in static_modules)

        extra_stage = None
        if public_header_changed and (selected_labels or needed_modules):
            test_stages = [
                stage["stage"]
                for stage in stages
                if any(test["label"] in selected_labels for test in stage["tests"])
            ]
            if test_stages:
                extra_stage = min(test_stages)
            else:
                module_stages = [
                    stage["stage"]
                    for stage in stages
                    if any(module in needed_modules for module in stage["build_modules"])
                ]
                extra_stage = min(module_stages) if module_stages else 0

        impacted_stages = []
        for stage in stages:
            impacted_stages.append(
                {
                    "stage": stage["stage"],
                    "build_modules": [
                        module for module in stage["build_modules"] if module in needed_modules
                    ],
                    "tests": [
                        test for test in stage["tests"] if test["label"] in selected_labels
                    ],
                    "extra_build_targets": (
                        [PUBLIC_HEADER_TARGET] if stage["stage"] == extra_stage else []
                    ),
                }
            )
        impacted["variants"][variant_key] = {"stages": impacted_stages}
    return impacted


def _platform_name(variant_name: str) -> str:
    return "windows" if variant_name.startswith("windows") else "linux"


def _platform_display(variant_name: str) -> str:
    return variant_name.replace("-", " ")


def _module_display(module: str) -> str:
    if module.startswith("sparkle_"):
        module = module[len("sparkle_"):]
    return module


def _test_display(label: str) -> str:
    if label.startswith("module-"):
        label = label[len("module-"):]
    return label.replace("-", "_")


def emit_github(plan):
    max_stages = max(len(variant["stages"]) for variant in plan["variants"].values())
    if max_stages > GITHUB_STAGE_COUNT:
        raise ValueError(
            f"CI stage plan has {max_stages} stages, but GITHUB_STAGE_COUNT is {GITHUB_STAGE_COUNT}"
        )
    lines = []
    for stage_index in range(GITHUB_STAGE_COUNT):
        build_entries = []
        test_entries = []
        for variant in VARIANTS:
            variant_plan = plan["variants"][variant["key"]]
            stage_plan = next(
                (entry for entry in variant_plan["stages"] if entry["stage"] == stage_index),
                None,
            )
            if stage_plan is None:
                continue
            platform = _platform_name(variant["name"])
            platform_display = _platform_display(variant["name"])
            common = {
                "platform": platform,
                "os": variant["os"],
                "preset": variant["preset"],
                "graphics": variant["graphics"],
            }
            for module in stage_plan["build_modules"]:
                build_entries.append(
                    {
                        **common,
                        "module": module,
                        "display_name": f"{_module_display(module)} - Build ({platform_display})",
                    }
                )
            extra_targets = stage_plan.get("extra_build_targets", [])
            pending_extra = " ".join(extra_targets)
            for test in stage_plan["tests"]:
                test_entries.append(
                    {
                        **common,
                        "test_targets": test["target"],
                        "test_labels": test["label"],
                        "extra_targets": pending_extra,
                        "display_name": f"{_test_display(test['label'])} - Test ({platform_display})",
                    }
                )
                pending_extra = ""
            if pending_extra:
                test_entries.append(
                    {
                        **common,
                        "test_targets": "",
                        "test_labels": "",
                        "extra_targets": pending_extra,
                        "display_name": f"public_headers - Build ({platform_display})",
                    }
                )
        outputs = (
            (f"build_{stage_index}", json.dumps({"include": build_entries}, separators=(",", ":"))),
            (f"test_{stage_index}", json.dumps({"include": test_entries}, separators=(",", ":"))),
            (f"build_needed_{stage_index}", "true" if build_entries else "false"),
            (f"test_needed_{stage_index}", "true" if test_entries else "false"),
        )
        for key, value in outputs:
            delimiter = f"__SPARKLE_STAGE_{key.upper()}__"
            lines.append(f"{key}<<{delimiter}")
            lines.append(value)
            lines.append(delimiter)
    lines.append("package_needed<<__SPARKLE_PACKAGE_NEEDED__")
    lines.append("true" if plan.get("package_needed", True) else "false")
    lines.append("__SPARKLE_PACKAGE_NEEDED__")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser()
    subparsers = parser.add_subparsers(dest="command", required=True)

    generate = subparsers.add_parser("generate")
    generate.add_argument("graph", type=Path)
    generate.add_argument("plan", type=Path)

    verify = subparsers.add_parser("verify")
    verify.add_argument("graph", type=Path)
    verify.add_argument("plan", type=Path)

    emit = subparsers.add_parser("emit-github")
    emit.add_argument("--plan", type=Path, required=True)
    emit.add_argument("--changed-files", type=Path)
    emit.add_argument("--output", type=Path)

    scope = subparsers.add_parser("needs-plan-validation")
    scope.add_argument("--changed-files", type=Path)

    args = parser.parse_args()
    try:
        if args.command == "generate":
            modules, tests, files, test_files = parse_graph(args.graph)
            validate_source_ownership(files, test_files, modules, tests)
            plan = generate_plan(modules, tests, files, test_files)
            args.plan.parent.mkdir(parents=True, exist_ok=True)
            args.plan.write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")
        elif args.command == "verify":
            modules, tests, files, test_files = parse_graph(args.graph)
            validate_source_ownership(files, test_files, modules, tests)
            generated = generate_plan(modules, tests, files, test_files)
            committed = json.loads(args.plan.read_text(encoding="utf-8"))
            validate_workflow(committed)
            if generated != committed:
                print(
                    "CI stage plan is out of date with CMake module graph. "
                    "Regenerate .github/ci/stage-plan.json using .github/scripts/ci_stage_plan.py.",
                    file=sys.stderr,
                )
                return 1
        elif args.command == "emit-github":
            plan = json.loads(args.plan.read_text(encoding="utf-8"))
            if args.changed_files is not None:
                changed_paths = [
                    line.strip()
                    for line in args.changed_files.read_text(encoding="utf-8").splitlines()
                    if line.strip()
                ]
                plan = compute_impact_plan(plan, changed_paths)
            content = emit_github(plan)
            if args.output is None:
                sys.stdout.write(content)
            else:
                args.output.parent.mkdir(parents=True, exist_ok=True)
                with args.output.open("a", encoding="utf-8") as output:
                    output.write(content)
        elif args.command == "needs-plan-validation":
            if args.changed_files is None or not args.changed_files.exists():
                needed = True
            else:
                changed_paths = [
                    line.strip()
                    for line in args.changed_files.read_text(encoding="utf-8").splitlines()
                    if line.strip()
                ]
                needed = any(not is_documentation_path(path) for path in changed_paths)
            print(f"configure_needed={'true' if needed else 'false'}")
    except ValueError as error:
        print(str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
