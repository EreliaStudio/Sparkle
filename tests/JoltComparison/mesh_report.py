import pathlib
import re
import sys

log = pathlib.Path(sys.argv[1])
output = pathlib.Path(sys.argv[2])
output.mkdir(parents=True, exist_ok=True)
rows = {}
for line in log.read_text(encoding="utf-8-sig", errors="replace").splitlines():
    if "[Convex mesh comparison]" not in line:
        continue
    fields = dict(re.findall(r"([a-z0-9_]+)=([^\s]+)", line))
    if "backend" not in fields:
        continue
    key = (int(fields["triangles"]), fields["motion"], int(fields["objects"]))
    rows.setdefault(key, {})[fields["backend"]] = fields

expected = {(t, m, n) for t in (8, 16, 32) for m in ("frontal", "oblique")
            for n in (1, 100, 500, 1000, 2000)}
report = [
    "# Sparkle mesh vs Jolt convex hull on the same runner", "",
    "Jolt 5.3.0, single thread, full simulation updates, same input vertices and voxel terrain.",
    "Sharp convex hull (zero convex radius); contact and solver semantics are different.",
    "Times are median milliseconds. Error columns are maximum positive wall penetration and tangential position error.",
    "The 1.5x goal is a timing target, not proof of equivalent collision response.", "",
    "| Triangles | Motion | Objects | Sparkle ms | Jolt ms | Ratio | Sparkle overlap | Jolt overlap | Sparkle lateral error | Jolt lateral error |",
    "|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|",
]
missing = []
for key in sorted(expected):
    pair = rows.get(key, {})
    if not {"Sparkle", "Jolt"} <= pair.keys():
        missing.append(key)
        continue
    a, b = pair["Sparkle"], pair["Jolt"]
    ratio = float(a["median_ms"]) / float(b["median_ms"])
    report.append(
        f"| {key[0]} | {key[1]} | {key[2]} | {float(a['median_ms']):.5f} | {float(b['median_ms']):.5f} | {ratio:.2f}x | "
        f"{float(a['max_wall_overlap']):.5f} | {float(b['max_wall_overlap']):.5f} | "
        f"{float(a['max_tangential_error']):.5f} | {float(b['max_tangential_error']):.5f} |"
    )
report += ["", f"Matched scenarios: {len(expected) - len(missing)}/{len(expected)}.", f"Missing: {missing}."]
(output / "comparison.md").write_text("\n".join(report) + "\n", encoding="utf-8")
if missing:
    raise SystemExit("Incomplete comparison")
