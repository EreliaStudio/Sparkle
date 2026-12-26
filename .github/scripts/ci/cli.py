"""Command-line entry point for the Sparkle CI plan components."""

import argparse
import json
import sys
from pathlib import Path

from .github import emit_github
from .graph import parse_graph, validate_source_ownership
from .impact import compute_impact_plan
from .stages import generate_plan
from .workflow import render_workflow


def _read_changed_paths(path: Path | None) -> list[str] | None:
    if path is None:
        return None
    return [
        line.strip()
        for line in path.read_text(encoding="utf-8").splitlines()
        if line.strip()
    ]


def _write_plan(path: Path, plan: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")


def _write_workflow(path: Path, plan: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(render_workflow(plan), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    subparsers = parser.add_subparsers(dest="command", required=True)

    generate = subparsers.add_parser("generate")
    generate.add_argument("graph", type=Path)
    generate.add_argument("plan", type=Path)
    generate.add_argument("workflow", type=Path)

    verify = subparsers.add_parser("verify")
    verify.add_argument("graph", type=Path)
    verify.add_argument("plan", type=Path)
    verify.add_argument("workflow", type=Path)

    emit = subparsers.add_parser("emit-github")
    emit.add_argument("--plan", type=Path, required=True)
    emit.add_argument("--changed-files", type=Path)
    emit.add_argument("--output", type=Path)

    args = parser.parse_args(argv)
    try:
        if args.command == "generate":
            graph = parse_graph(args.graph)
            validate_source_ownership(graph)
            plan = generate_plan(graph)
            _write_plan(args.plan, plan)
            _write_workflow(args.workflow, plan)
        elif args.command == "verify":
            graph = parse_graph(args.graph)
            validate_source_ownership(graph)
            generated_plan = generate_plan(graph)
            committed_plan = json.loads(args.plan.read_text(encoding="utf-8"))
            if generated_plan != committed_plan:
                print(
                    "CI stage plan is out of date with the CMake module graph. "
                    "Regenerate the plan and workflow from the CMake module graph.",
                    file=sys.stderr,
                )
                return 1
            expected_workflow = render_workflow(generated_plan)
            committed_workflow = args.workflow.read_text(encoding="utf-8")
            if committed_workflow != expected_workflow:
                print(
                    "CI workflow is out of date with the CI workflow template. "
                    "Regenerate the plan and workflow from the CMake module graph.",
                    file=sys.stderr,
                )
                return 1
        elif args.command == "emit-github":
            plan = json.loads(args.plan.read_text(encoding="utf-8"))
            changed_paths = _read_changed_paths(args.changed_files)
            if changed_paths is not None:
                plan = compute_impact_plan(plan, changed_paths)
            content = emit_github(plan)
            if args.output is None:
                sys.stdout.write(content)
            else:
                args.output.parent.mkdir(parents=True, exist_ok=True)
                with args.output.open("a", encoding="utf-8") as output:
                    output.write(content)
    except ValueError as error:
        print(str(error), file=sys.stderr)
        return 1
    return 0
