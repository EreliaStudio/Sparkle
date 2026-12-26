"""Compute dependency stages from the CMake module graph."""

from collections import defaultdict
from functools import lru_cache

from .config import (
    PUBLIC_HEADER_TARGET,
    STAGE_VARIANT_KEYS,
    SUPPORT_LABEL_PREFIXES,
)
from .graph import ModuleGraph, find_cycles, normalize_dep, strongly_connected_components


def _module_target_for_label(label: str) -> str:
    if not label.startswith("module-"):
        return ""
    return "sparkle_" + label[len("module-"):].replace("-", "_")


def build_variant(graph: ModuleGraph, include_graphics: bool) -> dict:
    included = {
        name: module
        for name, module in graph.modules.items()
        if include_graphics or not module.graphics
    }
    static_modules = {name for name, module in included.items() if module.kind == "static"}

    direct_dependencies = {
        name: sorted({
            dependency
            for raw in module.dependencies
            if (dependency := normalize_dep(raw)) in included
        })
        for name, module in included.items()
    }

    @lru_cache(None)
    def closure(name: str) -> frozenset[str]:
        seen: set[str] = set()
        stack = list(direct_dependencies.get(name, ()))
        while stack:
            dependency = stack.pop()
            if dependency in seen:
                continue
            seen.add(dependency)
            stack.extend(direct_dependencies.get(dependency, ()))
        return frozenset(seen)

    static_dependencies = {
        name: sorted(dependency for dependency in closure(name) if dependency in static_modules)
        for name in static_modules
    }
    components = strongly_connected_components(static_dependencies)
    component_of = {
        module: component
        for component, group in enumerate(components)
        for module in group
    }
    component_dependencies: dict[int, set[int]] = defaultdict(set)
    for module in static_modules:
        for dependency in static_dependencies[module]:
            if component_of[module] != component_of[dependency]:
                component_dependencies[component_of[module]].add(component_of[dependency])

    @lru_cache(None)
    def component_level(component: int) -> int:
        if not component_dependencies[component]:
            return 0
        return 1 + max(component_level(dependency) for dependency in component_dependencies[component])

    module_level = {
        module: component_level(component_of[module])
        for module in static_modules
    }
    build_by_stage: dict[int, list[str]] = defaultdict(list)
    for module in sorted(static_modules):
        build_by_stage[module_level[module]].append(module)

    def expand_modules(seeds: set[str]) -> set[str]:
        seen = set(seeds)
        stack = list(seeds)
        while stack:
            module = stack.pop()
            for dependency in direct_dependencies.get(module, ()):
                if dependency not in seen:
                    seen.add(dependency)
                    stack.append(dependency)
        return seen

    tests_by_stage: dict[int, list[dict]] = defaultdict(list)
    support_tests: list[dict] = []
    for test in graph.tests:
        label = test.label
        is_support = label.startswith(SUPPORT_LABEL_PREFIXES)
        if is_support:
            if not include_graphics:
                continue
        else:
            module_target = _module_target_for_label(label)
            if not module_target or module_target not in included:
                continue

        direct_modules = {
            dependency
            for raw_dependency in test.dependencies
            if (dependency := normalize_dep(raw_dependency)) in included
        }
        test_closure = expand_modules(direct_modules)
        static_closure = test_closure & static_modules
        entry = {
            "target": test.target,
            "label": label,
            "modules": sorted(test_closure),
        }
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


def generate_plan(graph: ModuleGraph) -> dict:
    for include_graphics in (True, False):
        cycles = find_cycles(graph, include_graphics)
        if cycles:
            raise ValueError(
                "CMake module dependency cycles are not allowed: "
                + "; ".join(" -> ".join(cycle) for cycle in cycles)
            )

    files_by_module: dict[str, list[str]] = defaultdict(list)
    for file_path, target in sorted(graph.files.items()):
        files_by_module[target].append(file_path)

    module_tree = {}
    for target, module in sorted(graph.modules.items()):
        dependencies = sorted({
            dependency
            for raw in module.dependencies
            if (dependency := normalize_dep(raw)) in graph.modules
        })
        module_tree[target] = {
            "kind": module.kind,
            "graphics": module.graphics,
            "dependencies": dependencies,
            "files": sorted(files_by_module.get(target, [])),
        }

    files_by_test_label: dict[str, list[str]] = defaultdict(list)
    for file_path, label in sorted(graph.test_files.items()):
        files_by_test_label[label].append(file_path)

    tests_by_target = {}
    for test in sorted(graph.tests, key=lambda item: item.target):
        tests_by_target[test.target] = {
            "label": test.label,
            "dependencies": sorted({
                dependency
                for raw in test.dependencies
                if (dependency := normalize_dep(raw)) in graph.modules
            }),
            "files": sorted(files_by_test_label.get(test.label, [])),
        }

    return {
        "schema": 2,
        "modules": module_tree,
        "tests": tests_by_target,
        "files": dict(sorted(graph.files.items())),
        "test_files": dict(sorted(graph.test_files.items())),
        "variants": {
            variant_key: build_variant(graph, variant_key == "graphics")
            for variant_key in STAGE_VARIANT_KEYS
        },
    }
