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
