#!/usr/bin/env python3
"""Compute and emit the dependency-stage CI plan for Sparkle modules."""

import argparse
import json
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
GITHUB_STAGE_COUNT = 13


def parse_graph(path: Path):
    modules = {}
    tests = []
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
    return modules, tests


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
        if label.startswith(SUPPORT_LABEL_PREFIXES):
            support_tests.append({"target": test["target"], "label": label})
            continue
        if not label.startswith("module-"):
            continue
        module_target = "sparkle_" + label[len("module-") :].replace("-", "_")
        if module_target not in included:
            continue
        resolved = set()
        for raw_dependency in test["deps"]:
            dependency = normalize_dep(raw_dependency)
            if dependency in interface_modules:
                resolved |= resolve(dependency)
            elif dependency in static_modules:
                resolved.add(dependency)
        level = max((module_level[dependency] for dependency in resolved), default=0)
        tests_by_stage[level].append({"target": test["target"], "label": label})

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


def generate_plan(modules, tests):
    return {
        "schema": 1,
        "variants": {
            "graphics": build_variant(modules, tests, True),
            "no-gpu": build_variant(modules, tests, False),
        },
    }


def emit_github(plan):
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
            common = {key: variant[key] for key in ("name", "os", "preset", "graphics")}
            if stage_plan["build_modules"]:
                build_entries.append(
                    {
                        **common,
                        "modules": " ".join(stage_plan["build_modules"]),
                    }
                )
            test_targets = [entry["target"] for entry in stage_plan["tests"]]
            test_labels = [entry["label"] for entry in stage_plan["tests"]]
            extra_targets = stage_plan.get("extra_build_targets", [])
            if test_targets or extra_targets:
                test_entries.append(
                    {
                        **common,
                        "test_targets": " ".join(test_targets),
                        "test_labels": " ".join(test_labels),
                        "extra_targets": " ".join(extra_targets),
                    }
                )
        for key, entries in (
            (f"build_{stage_index}", build_entries),
            (f"test_{stage_index}", test_entries),
        ):
            value = json.dumps({"include": entries}, separators=(",", ":"))
            delimiter = f"__SPARKLE_STAGE_{key.upper()}__"
            lines.append(f"{key}<<{delimiter}")
            lines.append(value)
            lines.append(delimiter)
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
    emit.add_argument("--output", type=Path)

    args = parser.parse_args()
    if args.command == "generate":
        modules, tests = parse_graph(args.graph)
        plan = generate_plan(modules, tests)
        args.plan.parent.mkdir(parents=True, exist_ok=True)
        args.plan.write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")
    elif args.command == "verify":
        modules, tests = parse_graph(args.graph)
        generated = generate_plan(modules, tests)
        committed = json.loads(args.plan.read_text(encoding="utf-8"))
        if generated != committed:
            print(
                "CI stage plan is out of date with CMake module graph. "
                "Regenerate .github/ci/stage-plan.json using .github/scripts/ci_stage_plan.py.",
                file=sys.stderr,
            )
            return 1
    elif args.command == "emit-github":
        plan = json.loads(args.plan.read_text(encoding="utf-8"))
        content = emit_github(plan)
        if args.output is None:
            sys.stdout.write(content)
        else:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            with args.output.open("a", encoding="utf-8") as output:
                output.write(content)
    return 0


if __name__ == "__main__":
    sys.exit(main())
