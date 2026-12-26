"""Classify changed paths and compute the minimal CI work for them."""

from .config import DOCUMENTATION_FILES, PUBLIC_HEADER_TARGET


def is_documentation_path(path: str) -> bool:
    return path.endswith(".md") or path in DOCUMENTATION_FILES


def classify_changed_path(path: str, plan: dict):
    path = path.strip().replace("\\", "/")
    if not path:
        return set(), set(), False, False

    if path in plan.get("test_files", {}):
        return set(), {plan["test_files"][path]}, False, False
    if path in plan.get("test_support_files", {}):
        return set(), set(plan["test_support_files"][path]), False, False
    file_record = plan.get("files", {}).get(path)
    if file_record is not None:
        is_public_header = (
            file_record["kind"] == "header" and file_record.get("public", True)
        )
        return (
            {file_record["module"]},
            set(),
            is_public_header,
            False,
        )

    if path in {"CMakeLists.txt", "CMakePresets.json", "vcpkg.json"} or path.startswith(
        ("cmake/", "tools/", ".github/")
    ):
        return set(), set(), False, True
    if is_documentation_path(path):
        return set(), set(), False, False
    return set(), set(), False, True


def compute_impact_plan(plan: dict, changed_paths: list[str]) -> dict:
    changed_modules: set[str] = set()
    changed_test_labels: set[str] = set()
    public_header_modules: set[str] = set()
    full_validation = False

    for path in changed_paths:
        modules, labels, is_public_header, is_full = classify_changed_path(path, plan)
        changed_modules |= modules
        changed_test_labels |= labels
        if is_public_header:
            public_header_modules |= modules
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
        variant_graphics = variant_plan.get("graphics", variant_key != "no-gpu")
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
            for _, test in tests:
                if (
                    test.get("owner_module") == module
                    or module in test.get("modules", [])
                ):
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

        header_check_needed = False
        if public_header_modules:
            if variant_graphics:
                header_check_needed = True
            else:
                header_check_needed = any(
                    not plan.get("modules", {}).get(module, {}).get("graphics", False)
                    for module in public_header_modules
                )

        extra_stage = None
        if header_check_needed:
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
        impacted["variants"][variant_key] = {
            "graphics": variant_graphics,
            "stages": impacted_stages,
        }
    return impacted
