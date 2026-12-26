"""Parse, validate, and query the CMake module graph."""

from dataclasses import dataclass, field
from pathlib import Path

from .config import REPOSITORY_ROOT


@dataclass(frozen=True)
class Module:
    target: str
    kind: str
    graphics: bool
    dependencies: tuple[str, ...]
    layer: str = ""


@dataclass(frozen=True)
class ModuleFile:
    module: str
    kind: str
    public: bool = True


@dataclass(frozen=True)
class TestSuite:
    target: str
    label: str
    owner_module: str
    dependencies: tuple[str, ...]
    layer: str = ""


@dataclass
class ModuleGraph:
    modules: dict[str, Module]
    tests: list[TestSuite]
    files: dict[str, ModuleFile]
    test_files: dict[str, str]
    test_support_files: dict[str, tuple[str, ...]] = field(default_factory=dict)


def normalize_dep(dependency: str) -> str:
    if dependency.startswith("sparkle::"):
        suffix = dependency[len("sparkle::"):].replace("::", "_").replace("-", "_")
        return "sparkle_" + suffix
    return dependency


def parse_graph(path: Path) -> ModuleGraph:
    modules: dict[str, Module] = {}
    tests: list[TestSuite] = []
    files: dict[str, ModuleFile] = {}
    test_source_labels: dict[str, set[str]] = {}

    for raw_line in path.read_text(encoding="utf-8").splitlines():
        if not raw_line:
            continue
        parts = raw_line.split("\t")
        record_type = parts[0]

        if record_type == "MODULE":
            _, target, kind, graphics, dependencies = parts[:5]
            layer = parts[5] if len(parts) > 5 else ""
            modules[target] = Module(
                target=target,
                kind=kind,
                graphics=graphics.upper() in ("ON", "TRUE", "1"),
                dependencies=tuple(dependencies.split()),
                layer=layer,
            )
        elif record_type == "TEST":
            _, target, label, owner_module, dependencies = parts[:5]
            layer = parts[5] if len(parts) > 5 else ""
            tests.append(
                TestSuite(
                    target=target,
                    label=label,
                    owner_module=owner_module,
                    dependencies=tuple(dependencies.split()),
                    layer=layer,
                )
            )
        elif record_type in ("SOURCE", "HEADER", "RESOURCE"):
            _, file_path, target = parts[:3]
            public = True
            if record_type == "HEADER" and len(parts) > 3:
                visibility = parts[3].strip().lower()
                if visibility in ("private", "internal"):
                    public = False
            file_record = ModuleFile(module=target, kind=record_type.lower(), public=public)
            if file_path in files and (
                files[file_path].module != file_record.module
                or files[file_path].kind != file_record.kind
            ):
                raise ValueError(f"File {file_path} is assigned to multiple modules or kinds")
            files[file_path] = file_record
        elif record_type == "TEST_SOURCE":
            _, file_path, label = parts[:3]
            test_source_labels.setdefault(file_path, set()).add(label)

    test_files: dict[str, str] = {}
    test_support_files: dict[str, tuple[str, ...]] = {}
    for file_path, labels in sorted(test_source_labels.items()):
        if len(labels) == 1:
            test_files[file_path] = next(iter(labels))
        else:
            test_support_files[file_path] = tuple(sorted(labels))

    return ModuleGraph(
        modules=modules,
        tests=tests,
        files=files,
        test_files=test_files,
        test_support_files=test_support_files,
    )


def strongly_connected_components(graph: dict[str, list[str]]) -> list[list[str]]:
    """Return all strongly connected components of a directed graph."""
    index: dict[str, int] = {}
    low: dict[str, int] = {}
    stack: list[str] = []
    on_stack: set[str] = set()
    components: list[list[str]] = []
    counter = 0

    def visit(node: str) -> None:
        nonlocal counter
        index[node] = low[node] = counter
        counter += 1
        stack.append(node)
        on_stack.add(node)

        for dependency in graph.get(node, ()):
            if dependency not in index:
                visit(dependency)
                low[node] = min(low[node], low[dependency])
            elif dependency in on_stack:
                low[node] = min(low[node], index[dependency])

        if low[node] != index[node]:
            return

        component: list[str] = []
        while True:
            current = stack.pop()
            on_stack.remove(current)
            component.append(current)
            if current == node:
                break
        components.append(sorted(component))

    for node in sorted(graph):
        if node not in index:
            visit(node)
    return components


def find_cycles(graph: ModuleGraph, include_graphics: bool) -> list[list[str]]:
    included = {
        name
        for name, module in graph.modules.items()
        if include_graphics or not module.graphics
    }
    edges = {
        name: sorted({
            dependency
            for raw in graph.modules[name].dependencies
            if (dependency := normalize_dep(raw)) in included
        })
        for name in included
    }
    cycles = []
    for component in strongly_connected_components(edges):
        if len(component) > 1 or (len(component) == 1 and component[0] in edges[component[0]]):
            cycles.append(component)
    return sorted(cycles)


def validate_source_ownership(graph: ModuleGraph, root: Path = REPOSITORY_ROOT) -> None:
    for file_path, file_record in sorted(graph.files.items()):
        if file_record.module not in graph.modules:
            raise ValueError(
                f"CI tree assigns {file_path} to unknown module {file_record.module}"
            )
        if not (root / file_path).is_file():
            raise ValueError(f"CI tree references missing file {file_path}")

    labels = {test.label for test in graph.tests}
    for test in graph.tests:
        if test.owner_module and test.owner_module not in graph.modules:
            raise ValueError(
                f"Test suite {test.target} references unknown owner module {test.owner_module}"
            )
    for file_path, label in sorted(graph.test_files.items()):
        if label not in labels:
            raise ValueError(f"CI tree assigns test file {file_path} to unknown suite {label}")
        if not (root / file_path).is_file():
            raise ValueError(f"CI tree references missing test file {file_path}")
    for file_path, support_labels in sorted(graph.test_support_files.items()):
        for label in support_labels:
            if label not in labels:
                raise ValueError(
                    f"CI tree assigns test file {file_path} to unknown suite {label}"
                )
        if not (root / file_path).is_file():
            raise ValueError(f"CI tree references missing test file {file_path}")

    for header in sorted((root / "include").rglob("*.hpp")):
        relative = header.relative_to(root).as_posix()
        if relative not in graph.files:
            raise ValueError(
                f"Public header {relative} is not declared by any module CMakeLists"
            )

    for resource in sorted((root / "resources").rglob("*")):
        if not resource.is_file():
            continue
        relative = resource.relative_to(root).as_posix()
        file_record = graph.files.get(relative)
        if file_record is None or file_record.kind != "resource":
            raise ValueError(
                f"Resource {relative} is not declared by any sparkle_add_resource call"
            )
