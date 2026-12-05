# Sparkle / Jolt reference comparison

This is an experimental, opt-in test harness, not a production dependency or a proposal to replace Sparkle's physics system.

## Run

Use the repository's normal Release toolchain and add `-DSPARKLE_BUILD_JOLT_COMPARISON=ON` to a configuration with `SPARKLE_BUILD_TESTS=ON`. Graphics can remain OFF for the numerical comparisons.

```sh
cmake --build build --target SparkleCoreTestSuite SparkleJoltComparison
ctest --test-dir build -R 'Core\.(PhysicsMotionBenchmark\.(CapsulesInVoxelChunks|CapsulesInNativeChunkColliderBaseline|ObliqueCapsulesInVoxelChunks|ObliqueCapsulesInNativeChunkColliderBaseline)|JoltComparisonBenchmark\..*)$' -V --parallel 1
```

With the normal Windows graphics configuration, also build `SparkleGraphicsTestSuite` and run `ctest --test-dir build -R 'Graphics\.JoltComparisonGoldenTest\.' -V --parallel 1`. The dedicated workflow publishes the log, CSV, Markdown report and animation artifacts.

## Controls and interpretation

- Jolt v5.3.0 is pinned and linked only to opt-in comparison executables.
- All implementations use the actual shared voxel fixture's baked depth triangles. No boxes are substituted for the terrain.
- The timing sweep follows the existing benchmark: 1/16/64/100/500/1000/2000 capsules, one wall chunk per capsule, fixed 16 ms tick, frontal or oblique velocity, 3 warm-ups and 30 measurements. Reset and result inspection are outside the timed interval.
- Jolt runs one simulation job thread (the caller), locked angular degrees of freedom, CCD LinearCast, zero gravity, friction, restitution and linear damping, and sleeping disabled. Sparkle runs its normal PhysicsSystem3D through EngineHeadless. Jolt's full rigid-body solver and Sparkle's motion solver are intentionally not assumed to implement identical contact semantics.
- Sparkle setup_ms includes voxel generation and collider attachment; Jolt setup_ms includes voxel generation and static mesh attachment, while total_setup_ms additionally includes dynamic body creation and broad-phase optimization. World initialization is excluded; these are diagnostic setup costs, not fully normalized construction benchmarks.
- Sparkle's phase stats are retained in its existing logs. Jolt's wall overlap and position error are reported independently of timing. A conservative 0.10-unit maximum wall-overlap smoke guard detects gross penetration; this is not the final acceptable contact tolerance.
- The shared 41-tick motion cases compare Jolt's final position/velocity to the fixture's established Sparkle expectations; differences are measurements, not automatic failures. Jolt's CCD can resolve tangential motion differently. A follow-up should compare Jolt CharacterVirtual, a matched narrow-phase query microbenchmark, threading/ISA configurations, fresh versus persistent contact caches, allocations and general rotations/penetration/moving-body cases before drawing a general performance conclusion.

## Visual review

The diagnostic animation test reuses the Sparkle rendering fixture and generates 18 scenes, including slopes and stairs. Each case produces three individual GIFs and a synchronized triple-panel GIF (left: MeshCollider; middle: ChunkCollider; right: Jolt). The common camera and geometry are used for each panel; the capsule is deliberately blue in all panels, so contact-specific colors are not confused with different solver semantics. Positions in the Jolt panel come directly from Jolt. Each sequence captures the starting frame and then 40 further poses, at 50 ms intervals. Existing approved golden GIFs are unchanged; these comparison outputs are candidates for review, not approved goldens or a pixel-equality gate.

## Scope of the first PR

This measures static voxel terrain versus translating capsules. It does not yet compare arbitrary ray/shape casts, angular CCD, general rigid-body interactions or Jolt's character controller. No performance target or speedup can be claimed before successful CI measurements on the same runner. The dedicated workflow uses a hosted runner, so results are indicative rather than a hard release budget.

## Voxel surface casts (after mesh optimization #135)

The additional query suite exercises actual oriented triangle meshes produced by the production voxel mesher. No convex replacement is made for the terrain, which has a floor, two side walls, a roof, and optionally a back wall. The two moving shapes are a closed triangulated cube and a closed triangulated octahedron. Sparkle uses MeshCollider on both participants, Jolt uses the exact convex hull of the same moving vertices (zero convex radius) against the identical static MeshShape. Both engines find the closest linear impact, with back faces enabled in Jolt; no initial overlaps, physics solver, rotation, or contact publication is timed.

The five geometric cases are tunnel passage, impact on the entrance frame, impact behind an opening, upward impact on the ceiling, and reverse entrance impact. Each is repeated on 1, 16, 64 and 256 copies of the voxel surface in a single mesh with separated tiles. Queries run in the final tile; the actual triangle counts are recorded, not inferred from tile counts. This yields 40 equivalent scenarios. For each, the analytic hit/miss and fraction are verified: Sparkle tolerance 1e-5, Jolt tolerance 0.005 in fraction, not world units. Jolt's collision tolerance and internal triangle processing remain engine-specific. The absolute fraction difference is reported. The 1.5x target applies only to these comparable operations; hosted-runner noise is not a hard gate.

Eight additional workloads test a baked, connected U-shaped voxel fork approaching two disconnected voxel posts. A short cast passes around the post with overlapping swept bounds but no intersection; a long cast reaches the bridge at fraction 0.75. Sparkle casts the actual concave triangle mesh. Jolt casts a static compound of three nonoverlapping zero-radius boxes whose union is exactly the same U shape; its target uses the same baked triangle mesh. This representation preserves the cavity and external boundary and is equivalent for these initially separated linear casts. Jolt still does not support arbitrary MeshShape-vs-MeshShape casting; the compound results must not be extrapolated to arbitrary concave meshes or treated as identical algorithms.

Each measured sample batches 256 repeated casts, 3 warm-ups and 30 measured samples. The engines alternate order each sample to reduce systematic timing bias. Mesh creation, BVH construction, registration and validation are excluded; the benchmark compares warm query costs only. The existing capsule/voxel physics benchmark remains separate, as do the existing comparison GIFs. The workflow publishes surface-casts.csv, concave-casts.csv and surface-comparison.md, with exactly 40 convex-hull and 8 compound paired rows required. Rotating or simultaneously moving arbitrary meshes, persistent contact publication, larger single contiguous voxel scenes, and more complex compound-convex representations remain follow-up benchmarks; no claim of equivalence or measured improvement is made for them.

## Mesh surface visual review

The optional graphical suite produces 36 additional candidate GIFs from the shared numerical fixture: ten paired casts (Sparkle left, Jolt right, plus individual panels) and two paired concave cases (native Sparkle mesh, exact Jolt compound, individual and side-by-side GIFs). Each uses 41 synchronized 50 ms frames. The gray obstacle is the actual voxel mesh; only occluding render triangles are omitted in the tunnel cutaway, never collision geometry. The moving surface is blue before the reported impact and red at or after the reported first-contact fraction. The position is the queried trajectory clamped at that engine's actual impact fraction, not a simulated physics response. The numerical fraction and hit/miss are verified by the test. The separate `voxel-mesh-golden-candidates` CI artifact is for visual approval; existing approved golden GIFs are unchanged.

The timing report includes mean, median, P95 and maximum batch-normalized query time, P95 and median ratios, casts/second and a clearly labeled linear extrapolation to 1,000 casts. It shows the count of valid cases meeting the 1.5x median target, and keeps convex and compound groups separate. Numerical suites are built and run before the separate graphics build so a rendering failure cannot suppress performance measurements. No setup, rendering or validation is timed. Repeated casts are warm queries, not a measure of whole-frame performance.
