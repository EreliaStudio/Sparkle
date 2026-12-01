"""Compare two successful BVH baseline artifacts without changing either reference."""
import argparse
import json
import pathlib
import sys


ENVIRONMENT_KEYS = (
    "configuration", "runner_os", "runner_arch", "runner_image", "processor",
    "logical_cpu_count", "seed",
)
IDENTITY_KEYS = ("kind", "scenario", "phase", "leaves")
WORKLOAD_KEYS = ("operations", "indexed_leaves", "sampled_queries", "candidates")
METRICS = (
    "mean_ns/op", "min_batch_ns/op", "p50_batch_ns/op", "p95_batch_ns/op",
    "p99_batch_ns/op", "max_batch_ns/op", "batch_stddev_ns/op", "total_ms", "ops/s",
    "allocation_count", "deallocation_count", "allocated_bytes", "freed_bytes",
    "live_bytes_before", "live_bytes_after", "peak_live_bytes", "bytes_per_indexed_leaf",
    "bvh_object_bytes", "intrusive_leaf_bytes", "test_leaf_bytes", "branch_bytes",
    "lease_bytes", "active_lease_capacity", "active_branches", "cached_branches",
    "height", "average_depth", "max_child_height_difference", "surface_area_ratio",
    "reference_nodes", "reference_branches", "reference_leaves",
    "layer_rejected", "tag_rejected", "bounds_rejected",
)


def load(path):
    result = json.loads(path.read_text(encoding="utf-8"))
    status = result.get("suite_status", {})
    if result.get("schema_version") != 1:
        raise ValueError(f"{path}: unsupported baseline schema")
    if not status.get("test_cases") or status.get("failures") != 0 or status.get("skipped") != 0:
        raise ValueError(f"{path}: benchmark suite incomplete, failed or skipped")
    if not result.get("measurements"):
        raise ValueError(f"{path}: missing BVH measurements")
    return result


def index(result):
    items = {}
    for item in result["measurements"]:
        key = tuple(item.get(field) for field in IDENTITY_KEYS)
        if key in items or None in key:
            raise ValueError(f"duplicate or incomplete measurement identity: {key}")
        items[key] = item
    return items


def compare(reference, candidate, allow_mismatch=False):
    mismatches = [key for key in ENVIRONMENT_KEYS if reference.get(key) != candidate.get(key)]
    if mismatches and not allow_mismatch:
        raise ValueError("environment differs: " + ", ".join(mismatches))
    if mismatches:
        print("WARNING: exploratory comparison only; environment differs: " + ", ".join(mismatches))
    old, new = index(reference), index(candidate)
    print(f"Reference: {reference.get('commit')} | Candidate: {candidate.get('commit')}")
    print("scenario | phase | kind | metric | reference | candidate | change")
    valid = True
    for key in sorted(old.keys() | new.keys()):
        if key not in old or key not in new:
            print(f"MISSING measurement: {key}")
            valid = False
            continue
        a, b = old[key], new[key]
        changed = [field for field in WORKLOAD_KEYS if a.get(field) != b.get(field)]
        if changed:
            print(f"CHANGED workload: {key}: {', '.join(changed)}")
            valid = False
            continue
        for metric in METRICS:
            if metric not in a and metric not in b:
                continue
            if metric not in a or metric not in b:
                print(f"MISSING metric: {key}: {metric}")
                valid = False
                continue
            before, after = a[metric], b[metric]
            change = f"{(after - before) / abs(before) * 100:+.2f}%" if before else (
                "0.00%" if after == 0 else "n/a (zero baseline)"
            )
            print(f"{key[1]} | {key[2]} | {key[0]} | {metric} | {before} | {after} | {change}")
    return valid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=pathlib.Path)
    parser.add_argument("candidate", type=pathlib.Path)
    parser.add_argument("--allow-environment-mismatch", action="store_true")
    args = parser.parse_args()
    try:
        valid = compare(load(args.reference), load(args.candidate), args.allow_environment_mismatch)
    except (OSError, ValueError, KeyError) as error:
        print(error, file=sys.stderr)
        return 2
    return 0 if valid else 1


if __name__ == "__main__":
    sys.exit(main())
