"""Emit GitHub Actions matrices and metadata from an impact plan."""

import json

from .config import VARIANTS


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


def _append_output(lines: list[str], key: str, value: str) -> None:
    delimiter = f"__SPARKLE_{key.upper()}__"
    lines.append(f"{key}<<{delimiter}")
    lines.append(value)
    lines.append(delimiter)


def emit_github(plan: dict) -> str:
    stage_count = max(
        len(variant["stages"])
        for variant in plan["variants"].values()
    )
    lines: list[str] = []

    for stage_index in range(stage_count):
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

            pending_extra = " ".join(stage_plan.get("extra_build_targets", []))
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

        _append_output(
            lines,
            f"build_{stage_index}",
            json.dumps({"include": build_entries}, separators=(",", ":")),
        )
        _append_output(
            lines,
            f"test_{stage_index}",
            json.dumps({"include": test_entries}, separators=(",", ":")),
        )
        _append_output(
            lines,
            f"build_needed_{stage_index}",
            "true" if build_entries else "false",
        )
        _append_output(
            lines,
            f"test_needed_{stage_index}",
            "true" if test_entries else "false",
        )

    _append_output(
        lines,
        "package_needed",
        "true" if plan.get("package_needed", True) else "false",
    )
    _append_output(
        lines,
        "plan_validation_needed",
        "true" if plan.get("plan_validation_needed", True) else "false",
    )
    return "\n".join(lines) + "\n"
