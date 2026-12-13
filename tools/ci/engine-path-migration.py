import json
import pathlib
import posixpath
import re
import subprocess

moves = json.loads(pathlib.Path("tools/ci/engine-path-migration.json").read_text())
reverse = {new: old for old, new in moves.items()}
headers = {old: new for old, new in moves.items() if old.endswith(".hpp")}
direct = {old.split("/", 1)[1]: new.split("/", 1)[1] for old, new in headers.items()}
assert len(headers) == 140 and len(direct) == len(headers)
for old, new in headers.items():
    expected = '#pragma once\n\n#include "' + new.split("/", 1)[1] + '"'
    assert pathlib.Path(old).read_text().strip() == expected, old
    assert pathlib.Path(new).is_file(), new

tracked = subprocess.check_output(["git", "ls-files", "-z"]).decode().split("\0")
tracked = [p for p in tracked if p]
available = set(tracked) - set(headers)
original = (set(tracked) - set(reverse)) | set(moves)
pattern = re.compile(r'^([ \t]*#[ \t]*include[ \t]*)(["<])([^">\r\n]+)([">])', re.M)
changed = []
cpp = {".cpp", ".hpp", ".h", ".cc", ".cxx", ".inl", ".ipp", ".hxx"}
for file in tracked:
    p = pathlib.Path(file)
    if file in headers or (p.suffix not in cpp and file not in ("include/sparkle", "include/sparkle_core", "include/sparkle_graphics")):
        continue
    before = p.read_bytes().decode("utf-8")
    old_file = reverse.get(file, file)
    def replace(match):
        prefix, opening, name, closing = match.groups()
        if name in direct:
            new_name = direct[name]
        else:
            old_relative = posixpath.normpath(posixpath.join(posixpath.dirname(old_file), name))
            current_relative = posixpath.normpath(posixpath.join(posixpath.dirname(file), name))
            target = moves.get(old_relative, old_relative)
            if old_relative in original and target in available and current_relative != target:
                new_name = posixpath.relpath(target, posixpath.dirname(file))
            else:
                new_name = name
        return prefix + opening + new_name + closing
    after = pattern.sub(replace, before)
    if after != before:
        p.write_bytes(after.encode("utf-8"))
        changed.append(file)
for old in headers:
    pathlib.Path(old).unlink()

# Update repository-local references in technical docs and build scripts.
for file in tracked:
    p = pathlib.Path(file)
    if not p.is_file() or file == "tools/ci/engine-path-migration.json" or file.startswith(".github/workflows/engine-path-migration"):
        continue
    if p.suffix not in {".md", ".cmake", ".py", ".ps1", ".yml", ".yaml", ".sh", ".json"} and p.name != "CMakeLists.txt":
        continue
    try:
        before = p.read_bytes().decode("utf-8")
    except UnicodeDecodeError:
        continue
    # Preserve immutable baseline links in the architecture audit.
    if file == "docs/architecture-review-v0.1.6.md":
        after = before.replace("Legacy headers forward to their canonical locations to avoid breaking consumers.", "Legacy include paths have been removed; consumers using individual headers must migrate to the canonical paths.").replace("The new umbrella headers use canonical paths. Other legacy include directives remain supported during migration; further cleanup can be done without changing the public API.", "All tracked C++ include directives have been migrated to canonical paths. No forwarding headers are retained.")
    else:
        after = re.sub(r'(?<![A-Za-z0-9_./-])(?:' + '|'.join(re.escape(k) for k in sorted(moves, key=len, reverse=True)) + r')(?![A-Za-z0-9_./-])', lambda m: moves[m.group()], before)
    if before != after:
        p.write_bytes(after.encode("utf-8"))

# Fail before committing if a legacy include or a broken moved relative reference remains.
for file in tracked:
    p = pathlib.Path(file)
    if not p.is_file() or (p.suffix not in cpp and file not in ("include/sparkle", "include/sparkle_core", "include/sparkle_graphics")):
        continue
    for m in pattern.finditer(p.read_bytes().decode("utf-8")):
        name = m.group(3)
        assert name not in direct, (file, name)
        resolved = posixpath.normpath(posixpath.join(posixpath.dirname(file), name))
        assert resolved not in headers, (file, name)
        if name.startswith(("./", "../")):
            old_relative = posixpath.normpath(posixpath.join(posixpath.dirname(reverse.get(file, file)), name))
            if old_relative in moves:
                assert resolved in available, (file, name)
assert all(not pathlib.Path(old).exists() for old in headers)
print(f"Removed {len(headers)} forwarding headers and migrated {len(changed)} C++ files.")
# Format only edited C++ files using the repository-pinned formatter.
if changed:
    for start in range(0, len(changed), 50):
        subprocess.run(["clang-format", "-i", "--style=file", *changed[start:start+50]], check=True)
