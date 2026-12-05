# Mesh optimization — pass 3

Baseline: merged PR #135 (25de28d3514c46b9d52f10cea4d8bff1671b261a).

## Production change

The linear mesh-pair sweep traverses initial world-space bounds and clips their overlap interval in time. A subtree cannot contain an earlier collision when its conservative interval falls entirely after the best verified impact. Leaf swept bounds use the current time limit as well. The previous geometric SAT and GJK witness validation remain in place. The physical contact tolerance and public API are unchanged.

The same-run baseline comparison includes the 32 previous synthetic cases and three layered-sweep cases with 64, 256 and 1024 triangles. This pass is experimental until CI reports actual results and existing regressions pass.

## External reference

Configure with SPARKLE_BUILD_JOLT_MESH_COMPARISON=ON to build SparkleJoltMeshComparison. Jolt is pinned to 5.3.0 and is not required by the engine or normal test builds.

- Closed convex bipyramids, 8/16/32 triangles; identical input vertices, Jolt convex radius 0.
- Identical baked voxel terrain mesh on both sides.
- One physics world at a time; Jolt single-threaded, zero gravity, friction and restitution; linear CCD; rotation locked. Sparkle uses its normal ECS and mesh collider physics.
- Frontal and oblique motion, 1/100/500/1000/2000 independent moving objects. 3 warmups and 20 measured ticks, 16 ms simulation step. Setup/reset and validation excluded from update timings.
- Report median, mean, P95, maximum, per-phase Sparkle timings and maximum wall overlap, wall gap, position/lateral error and residual normal velocity. Broad guard of 0.1 world units is not a new physics tolerance. Do not treat faster but incorrect motion as a success.
- Full physics updates are not identical algorithms or contact policies; Jolt cannot perform arbitrary concave mesh vs concave mesh collision. Do not extrapolate these ratios to that workload.

Timing target: Sparkle / Jolt <= 1.5 on equivalent, valid convex-vs-terrain motion. General concave mesh performance is measured against Sparkle's own baseline. This pass does not introduce solid penetration depth, new golden animations, persistent CCD manifolds, or a batching API. Existing graphical tests run through normal CI.
