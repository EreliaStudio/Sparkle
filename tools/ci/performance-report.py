"""Publish the benchmark output from the existing CTest execution, without rerunning tests."""

import argparse
import json
import os
import pathlib
import platform
import shutil
import xml.etree.ElementTree as ET


def cpu_model():
    cpuinfo = pathlib.Path("/proc/cpuinfo")
    if cpuinfo.is_file():
        for line in cpuinfo.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("model name"):
                return line.partition(":")[2].strip()
    return os.environ.get("PROCESSOR_IDENTIFIER") or platform.processor() or "unknown"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True, type=pathlib.Path)
    parser.add_argument("--configuration", required=True)
    parser.add_argument("--junit", default="performance-results.xml")
    args = parser.parse_args()
    log = args.build / "Testing" / "Temporary" / "LastTest.log"
    junit = args.build / args.junit
    measurements = []
    suite_status = {"test_cases": 0, "failures": None, "skipped": None}
    report = [
        "# Performance validation",
        "",
        f"Configuration: {args.configuration}; runner: "
        f"{os.environ.get('RUNNER_OS', 'local')} {os.environ.get('RUNNER_ARCH', '')}; "
        f"image: {os.environ.get('ImageVersion', 'unknown')}.",
        "",
    ]
    if junit.is_file():
        root = ET.parse(junit).getroot()
        cases = root.findall(".//testcase")
        failures = sum(case.find("failure") is not None or case.find("error") is not None for case in cases)
        skipped = sum(case.find("skipped") is not None for case in cases)
        suite_status = {"test_cases": len(cases), "failures": failures, "skipped": skipped}
        report += [
            f"Test cases: {len(cases)}; failures: {failures}; skipped: {skipped}.",
            "",
            "Case duration includes setup and is not the measured workload latency.",
            "",
        ]
    else:
        report += ["No JUnit output was produced.", ""]
    if log.is_file():
        shutil.copyfile(log, args.build / "performance.log")
        lines = [
            line.strip() for line in log.read_text(encoding="utf-8", errors="replace").splitlines()
            if line.strip().startswith(("[Chunk", "[Directional", "[Biome world performance]", "[BVH benchmark]", "[BVH memory]", "[BVH topology]", "[BVH traversal]"))
        ]
        if lines:
            report += ["Measured workload output (units are specified per metric):", "", "```text", *[line.split(" | raw_batches_count_ns=", 1)[0] for line in lines], "```", ""]
            for line in lines:
                if not line.startswith("[BVH "):
                    continue
                header, *fields = line.split(" | ")
                kind, phase = header[1:].split("] ", 1)
                item = {"kind": kind, "phase": phase}
                for field in fields:
                    if "=" not in field:
                        continue
                    key, value = field.split("=", 1)
                    if key == "raw_batches_count_ns":
                        item["batches_raw"] = [
                            {"operations": int(pair.split(":")[0]), "nanoseconds": float(pair.split(":")[1])}
                            for pair in value.split(",") if pair
                        ]
                        continue
                    try:
                        item[key] = int(value)
                    except ValueError:
                        try:
                            item[key] = float(value)
                        except ValueError:
                            item[key] = value
                measurements.append(item)
        else:
            report += ["No measurement lines were found; inspect performance.log.", ""]
    else:
        report += ["No CTest log was produced.", ""]
    baseline = {
        "schema_version": 1,
        "commit": os.environ.get("GITHUB_SHA", "local"),
        "run_id": os.environ.get("GITHUB_RUN_ID"),
        "configuration": args.configuration,
        "runner_os": os.environ.get("RUNNER_OS", platform.system()),
        "runner_arch": os.environ.get("RUNNER_ARCH", platform.machine()),
        "runner_image": os.environ.get("ImageVersion", "unknown"),
        "processor": cpu_model(),
        "suite_status": suite_status,
        "run_attempt": os.environ.get("GITHUB_RUN_ATTEMPT"),
        "logical_cpu_count": os.cpu_count(),
        "seed": 0x5A17B1,
        "measurements": measurements,
    }
    (args.build / "bvh-baseline.json").write_text(json.dumps(baseline, indent=2) + "\n", encoding="utf-8")
    output = "\n".join(report) + "\n"
    (args.build / "performance-report.md").write_text(output, encoding="utf-8")
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as file:
            file.write(output)
    print(output)


if __name__ == "__main__":
    main()
