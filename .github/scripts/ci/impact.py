"""Classify changed paths and compute the minimal CI work for them."""

import re

from .config import DOCUMENTATION_FILES, PUBLIC_HEADER_TARGET


def is_documentation_path(path: str) -> bool:
    return path.endswith(".md") or path in DOCUMENTATION_FILES


def module_label(module: str) -> str:
    if not module.startswith("sparkle_"):
        return ""
    return "module-" + module[len("sparkle_"):].replace("_", "-")


def classify_changed_path(path: str, plan: dict):
    path = path.strip().replace("\\", "/")
    if not path:
        return set(), set(), False, False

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
        if module_source:
            layer, module = module_source.groups()
            module_target = f"sparkle_{layer}_{module}"
            if module_target in plan.get("modules", {}):
                return {module_target}, set(), False, False
        return set(), set(), False, True
    if path.startswith("include/"):
        return set(), set(), False, True
    return set(), set(), False, True


def compute_impact_plan(plan: dict, changed_paths: list[str]) -> dict:
    changed_modules: set[str] = set()
    changed_test_labels: set[str] = set()
    public_header_changed = False
    full_validation = False

    for path in changed_paths:
        modules, labels, is_public_header, is_full = classify_changed_path(path, plan)
        changed_modules |= modules
        changed_test_labels |= labels
        public_header_changed = public_header_changed or is_public_header
        full_validation = full_validation or is_full

    package_needed = full_validation or bool(changed_modules)
    plan_validation_needed = any(not is_documentation_path(path) for path in changed_paths)

    if full_validation:
        return {
            **plan,
            "package_needed": True,
            "plan_validation_needed": plan_validation_needed,
        }

    impacted = {
        "schema": plan.get("schema", 1),
        "package_needed": package_needed,
        "plan_validation_needed": plan_validation_needed,
        "variants": {},
    }

    for variant_key, variant_plan in plan["variants"].items():
        stages = variant_plan["stages"]
        tests = [
            (stage["stage"], test)
            for stage in stages
            for test in stage["tests"]
        ]
        tests_by_label = {
            test["label"]: (stage_index, test)
            for stage_index, test in tests
        }
        selected_labels = {
            label
            for label in changed_test_labels
            if label in tests_by_label
        }

        for module in changed_modules:
            own_label = module_label(module)
            if own_label in tests_by_label:
                selected_labels.add(own_label)
            for _, test in tests:
                if module in test.get("modules", []):
                    selected_labels.add(test["label"])

        static_modules = {
            module
            for stage in stages
            for module in stage["build_modules"]
        }
        needed_modules: set[str] = set()
        for label in selected_labels:
            needed_modules.update(tests_by_label[label][1].get("modules", []))
        needed_modules.update(
            module for module in changed_modules if module in static_modules
        )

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
                        module
                        for module in stage["build_modules"]
                        if module in needed_modules
                    ],
                    "tests": [
                        test
                        for test in stage["tests"]
                        if test["label"] in selected_labels
                    ],
                    "extra_build_targets": (
                        [PUBLIC_HEADER_TARGET]
                        if stage["stage"] == extra_stage
                        else []
                    ),
                }
            )
        impacted["variants"][variant_key] = {"stages": impacted_stages}
    return impacted
