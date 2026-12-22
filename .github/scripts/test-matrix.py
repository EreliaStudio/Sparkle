#!/usr/bin/env python3
"""Emit the GitHub Actions test matrix from tests/TestModules.json."""
from __future__ import annotations

import json
import sys
from pathlib import Path


def fail(message: str) -> "NoReturn":
	print(f"test-matrix: {message}", file=sys.stderr)
	raise SystemExit(1)


def main() -> int:
	if len(sys.argv) != 2:
		fail("usage: test-matrix.py <manifest.json>")

	manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
	modules = manifest.get("modules")
	if not isinstance(modules, list) or not modules:
		fail("manifest has no modules")

	seen_ids: set[str] = set()
	seen_targets: set[str] = set()
	seen_labels: set[str] = set()
	for index, entry in enumerate(modules):
		if not isinstance(entry, dict):
			fail(f"module entry {index} is not an object")
		for field in ("id", "name", "target", "graphics", "run_tests"):
			if field not in entry:
				fail(f"module entry {index} is missing '{field}'")
		entry_id = entry["id"]
		target = entry["target"]
		if not entry_id or not target:
			fail(f"module entry {index} has an empty id or target")
		if entry_id in seen_ids:
			fail(f"duplicate module id '{entry_id}'")
		if target in seen_targets:
			fail(f"duplicate target '{target}'")
		seen_ids.add(entry_id)
		seen_targets.add(target)
		label = entry.get("test_label", "")
		if label:
			if label in seen_labels:
				fail(f"duplicate test label '{label}'")
			seen_labels.add(label)
		if entry.get("run_tests", True) and not label:
			fail(f"module '{entry_id}' runs tests but has no test_label")

	# A single-line JSON value keeps the GITHUB_OUTPUT entry simple and
	# avoids multi-line delimiter handling in the workflow.
	print("include=" + json.dumps(modules, separators=(",", ":")))
	print(f"count={len(modules)}")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
