"""Compute dependency stages from the CMake module graph."""

from collections import defaultdict
from functools import lru_cache

from .config import (
    PUBLIC_HEADER_TARGET,
    STAGE_VARIANTS,
)
from .graph import ModuleGraph, find_cycles, normalize_dep, strongly_connected_components


def _transitive_closure(dependencies: dict[str, list[str]], seeds) -> set[str]:
    reachable = set(seeds)
    stack = list(seeds)
    while stack:
        module = stack.pop()
        for dependency in dependencies.get(module, ()):
            if dependency not in reachable:
                reachable.add(dependency)
                stack.append(dependency)
    return reachable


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

    static_dependency_closure = {
        name: sorted(
            dependency
            for dependency in _transitive_closure(direct_dependencies, direct_dependencies[name])
            if dependency in static_modules and dependency != name
        )
        for name in static_modules
    }
    components = strongly_connected_components(static_dependency_closure)
    component_of = {
        module: component
        for component, group in enumerate(components)
        for module in group
    }
    component_dependencies: dict[int, set[int]] = defaultdict(set)
    for module in static_modules:
        for dependency in static_dependency_closure[module]:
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

    tests_by_stage: dict[int, list[dict]] = defaultdict(list)
    support_tests: list[dict] = []
    for test in graph.tests:
        label = test.label
        owner_module = test.owner_module
        is_support = not owner_module
        if is_support:
            if not include_graphics:
                continue
        elif owner_module not in included:
            continue

        direct_modules = {
            dependency
            for raw_dependency in test.dependencies
            if (dependency := normalize_dep(raw_dependency)) in included
        }
        if owner_module and owner_module in included:
            direct_modules.add(owner_module)
        test_closure = _transitive_closure(direct_dependencies, direct_modules)
        static_closure = test_closure & static_modules
        entry = {
            "target": test.target,
            "label": label,
            "owner_module": owner_module,
            "layer": test.layer,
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
    return {"graphics": include_graphics, "stages": stages}


def generate_plan(graph: ModuleGraph) -> dict:
    for include_graphics in (True, False):
        cycles = find_cycles(graph, include_graphics)
        if cycles:
            raise ValueError(
                "CMake module dependency cycles are not allowed: "
                + "; ".join(" -> ".join(cycle) for cycle in cycles)
            )

    files_by_module: dict[str, list[str]] = defaultdict(list)
    for file_path, file_record in sorted(graph.files.items()):
        files_by_module[file_record.module].append(file_path)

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
            "layer": module.layer,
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
            "owner_module": test.owner_module,
            "layer": test.layer,
            "dependencies": sorted({
                dependency
                for raw in test.dependencies
                if (dependency := normalize_dep(raw)) in graph.modules
            }),
            "files": sorted(files_by_test_label.get(test.label, [])),
        }

    files_plan = {}
    for file_path, file_record in sorted(graph.files.items()):
        record = {"module": file_record.module, "kind": file_record.kind}
        if file_record.kind == "header" and not file_record.public:
            record["public"] = False
        files_plan[file_path] = record

    return {
        "schema": 3,
        "modules": module_tree,
        "tests": tests_by_target,
        "files": files_plan,
        "test_files": dict(sorted(graph.test_files.items())),
        "test_support_files": {
            file_path: list(labels)
            for file_path, labels in sorted(graph.test_support_files.items())
        },
        "variants": {
            variant_key: build_variant(graph, include_graphics)
            for variant_key, include_graphics in STAGE_VARIANTS
        },
    }
