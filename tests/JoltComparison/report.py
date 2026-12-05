"""Summarize paired Sparkle/Jolt benchmark log lines; no inferred measurements."""
import argparse
import csv
from pathlib import Path
import re

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("log", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
rows = {}
for line in args.log.read_text(encoding="utf-8-sig", errors="replace").splitlines():
    if "[Capsule voxel physics]" not in line:
        continue
    values = dict(re.findall(r"([a-z0-9_]+)=([^\s]+)", line))
    if not {"collider", "motion", "capsules", "median_ms"} <= values.keys():
        continue
    key = (values["motion"], int(values["capsules"]), values["collider"])
    if key in rows:
        raise SystemExit(f"Duplicate measurement: {key}")
    rows[key] = values
backends = ("MeshCollider", "ChunkCollider", "Jolt-5.3.0-single-thread")
fields = ["motion", "capsules", "collider", "setup_ms", "total_setup_ms",
          "mean_ms", "median_ms", "p95_ms", "max_ms", "max_position_error",
          "max_wall_overlap"]
with (args.output / "measurements.csv").open("w", newline="", encoding="utf-8") as file:
    writer = csv.DictWriter(file, fields, extrasaction="ignore")
    writer.writeheader()
    writer.writerows(rows[key] for key in sorted(rows))
lines = ["# Capsule / voxel collision comparison", "",
         "Release, fixed 16 ms simulation step, 30 measured samples per case.",
         "Ratios above 1 mean Sparkle takes longer than Jolt.",
         "Setup definitions and solver semantics are not identical; see README.", "",
         "| Motion | Capsules | Mesh median ms | Chunk median ms | Jolt median ms | Mesh/Jolt | Chunk/Jolt |",
         "|---|---:|---:|---:|---:|---:|---:|"]
missing = []
for motion in ("frontal", "oblique"):
    for count in (1, 16, 64, 100, 500, 1000, 2000):
        group = [rows.get((motion, count, backend)) for backend in backends]
        if any(row is None for row in group):
            missing.append((motion, count))
            continue
        mesh, chunk, jolt = [float(row["median_ms"]) for row in group]
        if jolt <= 0:
            raise SystemExit(f"Invalid Jolt time for {motion}/{count}")
        lines.append(f"| {motion} | {count} | {mesh:.4f} | {chunk:.4f} | {jolt:.4f} | {mesh/jolt:.2f} | {chunk/jolt:.2f} |")
if missing:
    lines += ["", f"Missing paired measurements: {missing}"]
(args.output / "comparison.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
if missing:
    raise SystemExit("Incomplete comparison: see comparison.md")

# Surface-cast comparison is deliberately separate from full physics and from
# arbitrary concave/concave casts (which Jolt cannot perform).
surface_rows = {}
concave_rows = {}
for line in args.log.read_text(encoding="utf-8-sig", errors="replace").splitlines():
    if "[Voxel mesh comparison]" in line:
        values = dict(re.findall(r"([a-z0-9_]+)=([^\s]+)", line))
        key = (values["scenario"], values["probe"], int(values["chunks"]))
        if key in surface_rows:
            raise SystemExit(f"Duplicate surface measurement: {key}")
        surface_rows[key] = values
    elif "[Concave mesh benchmark]" in line:
        values = dict(re.findall(r"([a-z0-9_]+)=([^\s]+)", line))
        key = (values["scenario"], int(values["chunks"]))
        if key in concave_rows:
            raise SystemExit(f"Duplicate concave measurement: {key}")
        concave_rows[key] = values

expected_surface = {(scenario, probe, count)
                    for scenario in ("tunnel_clear", "tunnel_frame", "tunnel_backwall",
                                     "tunnel_ceiling", "tunnel_reverse")
                    for probe in ("box_surface", "octahedron")
                    for count in (1, 16, 64, 256)}
expected_concave = {(scenario, count)
                    for scenario in ("fork_bridge_hit", "fork_cavity_clear")
                    for count in (1, 16, 64, 256)}
surface_fields = ["scenario", "probe", "chunks", "triangles", "source_triangles",
                  "sparkle_median_ms", "sparkle_p95_ms", "jolt_median_ms", "jolt_p95_ms",
                  "ratio", "expected_hit", "sparkle_hit", "jolt_hit",
                  "sparkle_fraction", "jolt_fraction", "fraction_error"]
concave_fields = ["scenario", "chunks", "triangles", "source_triangles",
                  "sparkle_median_ms", "sparkle_p95_ms", "jolt"]
for filename, data, columns in (("surface-casts.csv", surface_rows, surface_fields),
                                 ("concave-casts.csv", concave_rows, concave_fields)):
    with (args.output / filename).open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, columns, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(data[key] for key in sorted(data))

lines = ["# Voxel surface casts", "",
         "Same baked oriented triangle surface; Sparkle uses MeshCollider and Jolt uses an exact convex hull for the moving probe.",
         "No physics solver or setup in timing. Ratios above 1 mean Sparkle is slower. Target 1.5x; no timing gate on hosted runners.", "",
         "| Scenario | Probe | Tiles | Target triangles | Sparkle median ms | Jolt median ms | Ratio | Fraction error |",
         "|---|---|---:|---:|---:|---:|---:|---:|"]
invalid = []
for key, row in sorted(surface_rows.items()):
    a, b = float(row["sparkle_median_ms"]), float(row["jolt_median_ms"])
    if a <= 0 or b <= 0:
        invalid.append(key)
        continue
    error = float(row["fraction_error"])
    if row["expected_hit"] != row["sparkle_hit"] or row["expected_hit"] != row["jolt_hit"]:
        invalid.append(key)
    if row["expected_hit"] == "1" and not 0 <= error <= 0.00501:
        invalid.append(key)
    lines.append(f"| {key[0]} | {key[1]} | {key[2]} | {row['triangles']} | {a:.6f} | {b:.6f} | {a/b:.2f}x | {error:.6f} |")

lines += ["", "## Arbitrary concave/concave surfaces (Sparkle only)", "",
          "No convex approximation or invented Jolt ratio.", "",
          "| Scenario | Tiles | Target triangles | Sparkle median ms | Sparkle p95 ms | Jolt |",
          "|---|---:|---:|---:|---:|---|"]
for key, row in sorted(concave_rows.items()):
    lines.append(f"| {key[0]} | {key[1]} | {row['triangles']} | {float(row['sparkle_median_ms']):.6f} | {float(row['sparkle_p95_ms']):.6f} | Unsupported |")
lines += ["", f"Paired surface cases: {len(surface_rows)}/40; Sparkle-only concave cases: {len(concave_rows)}/8."]
(args.output / "surface-comparison.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
if set(surface_rows) != expected_surface or set(concave_rows) != expected_concave or invalid:
    raise SystemExit(f"Incomplete or invalid surface comparison: missing={expected_surface-set(surface_rows)}, concave_missing={expected_concave-set(concave_rows)}, invalid={invalid}")
