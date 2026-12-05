"""Summarize paired Sparkle/Jolt benchmark log lines; no inferred measurements."""
import argparse
import csv
import math
import statistics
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
timing_fields = ["sparkle_mean_ms", "sparkle_median_ms", "sparkle_p95_ms", "sparkle_max_ms",
                 "jolt_mean_ms", "jolt_median_ms", "jolt_p95_ms", "jolt_max_ms",
                 "ratio", "p95_ratio", "sparkle_ms_per_1000", "jolt_ms_per_1000",
                 "sparkle_casts_per_second", "jolt_casts_per_second", "target_met"]
validation_fields = ["expected_hit", "sparkle_hit", "jolt_hit", "sparkle_fraction",
                     "jolt_fraction", "fraction_error"]
invalid = []
ratios = {}
for group, data in (("convex_hull", surface_rows), ("compound_3_boxes", concave_rows)):
    ratios[group] = []
    for key, row in sorted(data.items()):
        try:
            timings = [float(row[field]) for field in timing_fields[:8]]
            a, b = float(row["sparkle_median_ms"]), float(row["jolt_median_ms"])
            p, q = float(row["sparkle_p95_ms"]), float(row["jolt_p95_ms"])
            error = float(row["fraction_error"])
            if not all(math.isfinite(value) and value > 0 for value in timings):
                raise ValueError("nonpositive or nonfinite timing")
            if row["expected_hit"] not in ("0", "1") or row["expected_hit"] != row["sparkle_hit"] or row["expected_hit"] != row["jolt_hit"]:
                raise ValueError("hit/miss mismatch")
            if row["expected_hit"] == "1" and not 0 <= error <= 0.00501:
                raise ValueError("impact fraction mismatch")
            row.update(ratio=a/b, p95_ratio=p/q, sparkle_ms_per_1000=a*1000,
                       jolt_ms_per_1000=b*1000, sparkle_casts_per_second=1000/a,
                       jolt_casts_per_second=1000/b, target_met=a/b <= 1.5)
            ratios[group].append(a/b)
        except (KeyError, ValueError, ZeroDivisionError) as exc:
            invalid.append((group, key, str(exc)))
surface_fields = ["scenario", "probe", "chunks", "triangles", "source_triangles"] + timing_fields + validation_fields
concave_fields = ["scenario", "chunks", "triangles", "source_triangles", "jolt"] + timing_fields + validation_fields
for filename, data, columns in (("surface-casts.csv", surface_rows, surface_fields),
                                 ("concave-casts.csv", concave_rows, concave_fields)):
    with (args.output / filename).open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, columns, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(data[key] for key in sorted(data))
lines = ["# Voxel mesh collision: closest linear cast", "",
         "Release, same runner; 3 warm-ups and 30 measured batches of 256 queries per engine and case.",
         "Timing includes the public scene query and returned result, not construction, validation, rendering or a full physics update.",
         "Sparkle uses MeshCollider. Jolt uses an exact convex hull or a three-box compound against the same baked voxel MeshShape.",
         "A ratio above 1 means Sparkle is slower. The 1.5x target is descriptive, not a hosted CI timing gate.",
         "ms/1000 is a linear extrapolation of warm per-query median, not a measured physics frame.", "",
         "| Representation | Valid cases | Within 1.5x | Geometric mean ratio | Median ratio | Worst ratio |",
         "|---|---:|---:|---:|---:|---:|"]
for group, values in ratios.items():
    if values:
        lines.append(f"| {group} | {len(values)} | {sum(v <= 1.5 for v in values)} | {statistics.geometric_mean(values):.2f}x | {statistics.median(values):.2f}x | {max(values):.2f}x |")
    else:
        lines.append(f"| {group} | 0 | - | - | - | - |")
for title, data in (("Convex probe vs voxel surface", surface_rows),
                    ("Concave U-shaped mesh vs voxel posts: exact compound reference", concave_rows)):
    lines += ["", f"## {title}", "",
              "| Scenario | Probe | Tiles | Triangles | Sparkle median us | Jolt median us | Sparkle P95 us | Jolt P95 us | Ratio | ms/1000 Sparkle/Jolt | Target |",
              "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|"]
    for key, row in sorted(data.items()):
        if "target_met" not in row:
            continue
        lines.append(f"| {row['scenario']} | {row.get('probe', row.get('jolt', '-'))} | {row['chunks']} | {row['triangles']} | {float(row['sparkle_median_ms'])*1000:.3f} | {float(row['jolt_median_ms'])*1000:.3f} | {float(row['sparkle_p95_ms'])*1000:.3f} | {float(row['jolt_p95_ms'])*1000:.3f} | {row['ratio']:.2f}x | {row['sparkle_ms_per_1000']:.3f}/{row['jolt_ms_per_1000']:.3f} | {'OK' if row['target_met'] else 'above'} |")
lines += ["", f"Paired hull cases: {len(surface_rows)}/40; paired compound cases: {len(concave_rows)}/8.",
          "Arbitrary triangle mesh vs arbitrary triangle mesh is still unsupported by Jolt. Compound measurements apply only to this exact decomposition and nonoverlapping starting poses."]
if invalid:
    lines += ["", f"Invalid cases: {invalid}"]
(args.output / "surface-comparison.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
if missing or set(surface_rows) != expected_surface or set(concave_rows) != expected_concave or invalid:
    raise SystemExit(f"Incomplete or invalid comparison: capsule_missing={missing}, surface_missing={expected_surface-set(surface_rows)}, concave_missing={expected_concave-set(concave_rows)}, invalid={invalid}")
