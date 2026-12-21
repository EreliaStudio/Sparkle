"""Validate public header and source include edges against the CMake target DAG.

The script parses the explicit target ownership and public dependencies from
the top-level CMakeLists.txt. It fails when a public header or source includes a
public header from a target outside its declared dependency closure, when a
public header depends on a private src/ header, when the umbrella headers do
not cover a public header, or when the public-header compile check list drifts.
"""

from __future__ import annotations

from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
import re
import sys

REPO_ROOT = Path(__file__).resolve().parents[2]
INCLUDE_ROOT = REPO_ROOT / "include"
SRC_ROOT = REPO_ROOT / "src"

# Explicit exceptions must be rare and documented with a rationale.
ALLOWED_INCLUDE_EXCEPTIONS: set[tuple[str, str]] = set()

HEADER_PREFIX_OWNERS: tuple[tuple[str, str], ...] = (
    ("asset/", "sparkle_asset"),
    ("base/", "sparkle_base"),
    ("container/", "sparkle_container"),
    ("contract/", "sparkle_contract"),
    ("design_pattern/", "sparkle_design_pattern"),
    ("geometry/", "sparkle_geometry"),
    ("math/", "sparkle_math"),
    ("primitive3d/", "sparkle_primitive3d"),
    ("runtime/", "sparkle_runtime"),
    ("system/", "sparkle_system"),
    ("threading/", "sparkle_threading"),
    ("type/", "sparkle_type"),
    ("network/", "sparkle_network"),
    ("platform/", "sparkle_platform"),
    ("gpu/", "sparkle_gpu"),
    ("application/", "sparkle_application"),
    ("widget/", "sparkle_widget"),
    ("engine/light/", "sparkle_engine_lighting"),
    ("engine/lighting/", "sparkle_engine_lighting"),
    ("engine/shadow_map/", "sparkle_engine_shadow_map"),
    ("engine/voxel/", "sparkle_voxel_rendering"),
    ("engine/world/", "sparkle_voxel_rendering"),
    ("engine/rendering/", "sparkle_rendering"),
    ("engine/model3d/", "sparkle_model3d_rendering"),
    ("engine/", "sparkle_engine"),
    ("simulation/collision/", "sparkle_collision"),
    ("simulation/light/", "sparkle_light"),
    ("simulation/model3d/", "sparkle_model3d"),
    ("simulation/physics/", "sparkle_physics"),
    ("simulation/voxel/", "sparkle_voxel"),
    ("simulation/world/", "sparkle_world"),
    ("simulation/runtime/", "sparkle_simulation_runtime"),
    ("simulation/", "sparkle_simulation_core"),
    ("sparkle_core.hpp", "sparkle_core"),
    ("sparkle_core", "sparkle_core"),
    ("sparkle_simulation.hpp", "sparkle_simulation"),
    ("sparkle_simulation", "sparkle_simulation"),
    ("sparkle_graphics.hpp", "sparkle_graphics"),
    ("sparkle_graphics", "sparkle_graphics"),
    ("sparkle.hpp", "sparkle"),
    ("sparkle", "sparkle"),
)

UMBRELLAS = ("sparkle_core.hpp", "sparkle_simulation.hpp", "sparkle_graphics.hpp", "sparkle.hpp")
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.M)
TOKEN_RE = re.compile(r'"[^"]+"|[^\s()]+')


@dataclass(frozen=True)
class TargetGraph:
    sources: dict[str, tuple[str, ...]]
    dependencies: dict[str, frozenset[str]]
    public_dependencies: dict[str, frozenset[str]]


def _tokens(text: str) -> list[str]:
    return [token.strip('"') for token in TOKEN_RE.findall(text)]


def parse_target_graph(cmake_path: Path) -> TargetGraph:
    text = cmake_path.read_text(encoding="utf-8")
    variables: dict[str, list[str]] = {}
    for match in re.finditer(r"\bset\(\s*([A-Za-z0-9_]+)\s+([^)]*?)\)", text, re.S):
        name, value = match.groups()
        if "(" in value or ")" in value:
            continue
        variables[name] = _tokens(value)

    def expand(tokens: list[str], seen: set[str] | None = None) -> list[str]:
        seen = set() if seen is None else set(seen)
        result: list[str] = []
        for token in tokens:
            variable = re.fullmatch(r"\$\{([A-Za-z0-9_]+)\}", token)
            if variable:
                name = variable.group(1)
                if name in seen:
                    continue
                seen.add(name)
                result.extend(expand(variables.get(name, []), seen))
            else:
                result.append(token)
        return result

    sources: dict[str, list[str]] = {}
    for match in re.finditer(
        r"sparkle_add_(?:static|interface)_module\(\s*([A-Za-z0-9_]+)\s+[A-Za-z0-9_]+(.*?)\)",
        text,
        re.S,
    ):
        target, rest = match.groups()
        sources[target] = [token for token in _tokens(rest) if token.endswith(".cpp")]

    targets = set(sources)
    dependencies: dict[str, set[str]] = defaultdict(set)
    public_dependencies: dict[str, set[str]] = defaultdict(set)
    for match in re.finditer(r"target_link_libraries\(\s*([A-Za-z0-9_]+)(.*?)\)", text, re.S):
        target, rest = match.groups()
        scope = "PUBLIC"
        for token in expand(_tokens(rest)):
            if token in ("PUBLIC", "PRIVATE", "INTERFACE"):
                scope = token
                continue
            if token not in targets:
                continue
            dependencies[target].add(token)
            if scope in ("PUBLIC", "INTERFACE"):
                public_dependencies[target].add(token)

    return TargetGraph(
        sources={target: tuple(paths) for target, paths in sources.items()},
        dependencies={target: frozenset(values) for target, values in dependencies.items()},
        public_dependencies={target: frozenset(values) for target, values in public_dependencies.items()},
    )


def closure(start: str, graph: dict[str, frozenset[str]]) -> set[str]:
    seen: set[str] = set()
    pending = [start]
    while pending:
        target = pending.pop()
        if target in seen:
            continue
        seen.add(target)
        pending.extend(graph.get(target, ()))
    return seen


def build_owner_map(graph: TargetGraph, public_headers: dict[str, Path]) -> dict[str, str]:
    owners: dict[str, str] = {}
    for target, source_paths in graph.sources.items():
        for source in source_paths:
            if not source.startswith("src/"):
                continue
            header = source[4:-4] + ".hpp"
            if header in public_headers:
                owners[header] = target
    for header in public_headers:
        if header in owners:
            continue
        for prefix, owner in HEADER_PREFIX_OWNERS:
            if header.startswith(prefix):
                owners[header] = owner
                break
    return owners


def resolve_public_includes(path: Path, public_headers: dict[str, Path]) -> tuple[list[str], list[str]]:
    public: list[str] = []
    private: list[str] = []
    for kind, target in INCLUDE_RE.findall(path.read_text(encoding="utf-8", errors="ignore")):
        target = target.strip()
        if kind == "<":
            if target in public_headers:
                public.append(target)
            continue
        found = False
        for base in (path.parent, INCLUDE_ROOT):
            try:
                relative = (base / target).resolve().relative_to(INCLUDE_ROOT.resolve()).as_posix()
            except ValueError:
                continue
            if relative in public_headers:
                public.append(relative)
                found = True
                break
        if found:
            continue
        # Quoted includes resolving inside src are private implementation headers.
        for base in (path.parent, SRC_ROOT):
            try:
                resolved = (base / target).resolve()
                resolved.relative_to(SRC_ROOT.resolve())
            except ValueError:
                continue
            if resolved.is_file():
                private.append(resolved.relative_to(REPO_ROOT).as_posix())
                break
    return public, private


def main() -> int:
    graph = parse_target_graph(REPO_ROOT / "CMakeLists.txt")
    public_headers = {
        path.relative_to(INCLUDE_ROOT).as_posix(): path
        for path in INCLUDE_ROOT.rglob("*")
        if path.is_file() and (path.suffix == ".hpp" or path.suffix == "")
    }
    owners = build_owner_map(graph, public_headers)
    errors: list[str] = []

    for header in sorted(public_headers):
        if header not in owners:
            errors.append(f"public header has no owning target: {header}")

    for header in sorted(public_headers):
        owner = owners.get(header)
        if owner is None:
            continue
        allowed = closure(owner, graph.public_dependencies)
        includes, private = resolve_public_includes(public_headers[header], public_headers)
        for private_path in private:
            errors.append(f"{header} [{owner}] includes private header {private_path}")
        for included in includes:
            included_owner = owners.get(included)
            if included_owner is None:
                continue
            if included_owner not in allowed and (header, included) not in ALLOWED_INCLUDE_EXCEPTIONS:
                errors.append(
                    f"{header} [{owner}] includes {included} [{included_owner}] outside public dependency closure"
                )

    for source, owner in sorted(
        (source, target)
        for target, paths in graph.sources.items()
        for source in paths
    ):
        path = REPO_ROOT / source
        if not path.is_file():
            errors.append(f"CMake source does not exist: {source}")
            continue
        allowed = closure(owner, graph.dependencies)
        pending = [path]
        seen: set[Path] = set()
        while pending:
            current = pending.pop()
            if current in seen:
                continue
            seen.add(current)
            includes, private = resolve_public_includes(current, public_headers)
            for included in includes:
                included_owner = owners.get(included)
                if included_owner is None:
                    continue
                if included_owner not in allowed and (current.relative_to(REPO_ROOT).as_posix(), included) not in ALLOWED_INCLUDE_EXCEPTIONS:
                    errors.append(
                        f"{current.relative_to(REPO_ROOT).as_posix()} [{owner}] includes {included} [{included_owner}] outside dependency closure"
                    )
            for private_path in private:
                pending.append(REPO_ROOT / private_path)

    # Every public .hpp header must be reachable from a layer umbrella.
    renderable_headers = {
        header for header in public_headers
        if header.endswith(".hpp") and not header.startswith("sparkle")
    }
    reachable: set[str] = set()
    pending = list(UMBRELLAS)
    while pending:
        header = pending.pop()
        if header in reachable or header not in public_headers:
            continue
        reachable.add(header)
        includes, _ = resolve_public_includes(public_headers[header], public_headers)
        pending.extend(includes)
    for header in sorted(renderable_headers - reachable):
        errors.append(f"public header is not reachable from any umbrella: {header}")

    # The per-header compile check list must cover every public header.
    manifest = REPO_ROOT / "tests/PublicHeaders/CMakeLists.txt"
    if manifest.is_file():
        listed = set(re.findall(r'^    "([^"]+)"$', manifest.read_text(encoding="utf-8"), re.M))
        actual = set(public_headers)
        for header in sorted(actual - listed):
            errors.append(f"public header is missing from tests/PublicHeaders/CMakeLists.txt: {header}")
        for header in sorted(listed - actual):
            errors.append(f"tests/PublicHeaders/CMakeLists.txt lists a missing header: {header}")

    if errors:
        print(f"Layer dependency check failed with {len(errors)} issue(s):", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1
    print(f"Layer dependency check passed ({len(public_headers)} public headers, {len(graph.sources)} targets).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
