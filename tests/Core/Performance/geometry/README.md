# BVH benchmark baseline

Run the Release build with:

```sh
ctest --test-dir build/standard-test/tests/Core -L '^Benchmark$' -R 'BVH(Benchmark|MemoryBenchmark)' --verbose --parallel 1 --output-junit benchmark-results.xml
python tools/ci/performance-report.py --build build/standard-test/tests/Core --configuration Release --junit benchmark-results.xml
```

Compare matching scenario, phase, architecture, toolchain, build configuration and runner image.
Each CI run publishes `bvh-baseline.json` in the Core evidence artifact (Linux and Windows)
and the Windows Graphics Benchmark artifact. Keep an unmodified successful baseline run as the reference;
do not infer improvements from a different host or failed run.

- Time benchmarks use batches of up to 256 operations. Raw batch durations and operation counts are retained.
  Percentiles are of batch means, not individual operation latency. The timer excludes scene construction,
  reporting and reference verification except for the explicitly measured BVH operations.
- Topology metrics include height, average leaf depth, maximum child height imbalance, total node area divided
  by root area, active/cached branches, object size and lease capacity.
- Traversal metrics are an untimed reference traversal of the current topology following the current
  filtering and early-out order. They are not instrumentation of the actual timed query implementation.
- Memory benchmarks run in a separate executable with replacement C++ allocation functions.
  Reported bytes are requested C++ heap bytes, excluding allocator metadata, fragmentation, stack,
  OS RSS, and direct malloc calls. External leaves are prepared before tracking; their intrusive and
  concrete object sizes are reported separately. Counters track construction, insertion, queries,
  unchanged/moving leaves, category edits, half/full removal, recycled insertion and destruction.
  Peak is live tracked requested bytes during each phase. No hard latency or memory budget is set yet.
- Use the existing functional and sanitizer tests for correctness. The memory executable checks that
  all tracked heap allocations have been released on tree destruction.

## Comparing two runs

```sh
python tools/ci/compare-bvh-baselines.py reference/bvh-baseline.json candidate/bvh-baseline.json
```

The comparison prints changes per operation and flags missing scenarios, changed workloads and mismatched
environments. A positive percentage means the candidate value increased; it is not always an improvement
(e.g. lower latency is preferable, higher throughput is preferable). Use `--allow-environment-mismatch`
only for exploratory cross-machine comparisons, never for a definitive performance claim. The JSON also
records test status; incomplete or failing suites are not accepted as a baseline.
