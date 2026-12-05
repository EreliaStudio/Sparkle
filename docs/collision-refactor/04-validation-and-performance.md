# Validation and performance requirements (draft)

## Correctness gate

G3 approves one mesh-only collision pipeline. Test generated primitive meshes against identical manually supplied meshes; benchmark different tessellation levels and measure geometric approximation separately from collision algorithm error. Do not compare an approximate mesh against an ideal analytic primitive as if their geometry were identical.

G4 approves a fixed physical residual penetration tolerance; working value 0.02 U. Validate on small and large objects, thin barriers, resting contacts and repeated inward motion. Report actual residuals and unresolved cases separately. Do not reuse the physical tolerance as triangle intersection epsilon or CCD error threshold, and do not claim a performance improvement until measured.

G5 approves positive uniform/nonuniform scale with translation and rotation. Test transformed world geometry, conservative bounds, ray normals and composed parent/child transforms against independent transformed-triangle references. Test negative/zero scale handling. Benchmark rigid versus scaled instances, including pose publication and shared geometry. Continuous scale-change CCD remains pending G5.1.

Before selecting algorithms, write expected outputs for every P0 case and decide tolerances and remaining query/feature sidedness details. G2 approves one-sided physical blocking: test front impact, rear crossing, reversed winding, relative motion of both bodies, seams, grazing and articulated rotation. G2.1 approves front-face-only raycasts: test opposite directions, reversed winding, back-face exit from a closed convex shell, and consistent nearest/any/all behavior. Preserve a distinction between raw surface intersection and blocking response. Compare one-sided versus two-sided candidate processing only as a research measurement, not a change of contract. G1 is approved: surface-only collision; complete containment with no surface contact must be a miss, not an error. Add numeric regressions for spawn/teleport containment and prevention of continuous motion through the blocking side of a thin wall. Independent analytic oracles for simple known shapes and trajectories; randomized property tests against a slower independent reference where feasible. Test symmetry (reverse roles/relative motion), translation/rotation invariance in supported range, index ordering, subdivision of equivalent surfaces, supported scaled inputs and rejection of unsupported mirrored/zero-scale transforms, multiple hits, initial overlap and degenerates. If a geometric result is ambiguous under the accepted tolerance, document the ambiguity rather than treating an old implementation as ground truth. Explicitly test unresolved status. Test with EngineHeadless and rendered Engine, real voxel meshes, model attachments and animation.

Golden GIFs: stable scene/camera, gray obstacles, blue start/current path, gray intended destination or ghost outline, red actual impact, green distance/progress bar with a consistent meaning. Render the real collision mesh and actual reported contacts, not an oracle-created animation. Include clear and blocked cases, both views where necessary; cutaways are visual only and must be documented. For articulated cases show moving part, pivot/rotation and root path; for two movers show both trajectories. Approve GIFs manually before promoting to expected assets. Compare numerical results independently from pixel tests. Keep original approved GIFs retrievable at the baseline commit, reauthor when semantics change.

## Benchmark families

| Family | Suggested workload | Report |
|---|---|---|
| Geometry primitives | triangle hit, miss, coplanar, degenerate, near contact | ns/us, correctness, fallback rate |
| Surface pairs | 12–100,000 triangles, real voxel and model meshes; dense/sparse, hits and AABB-overlapping misses | us/query, candidate triangle pairs, traversal counts |
| Linear / angular / combined CCD | same scenes, slow/fast, near-grazing, competing hits | median/P95, fraction error, unresolved |
| Articulated model | 1, 16, 64, 256 models, 5–50 moving rigid elements | pose publication, query latency, rebuild/refit cost |
| Scene update | 1, 16, 64, 100, 500, 1,000, 2,000 moving objects, static terrain and moving pairs | ms/update, phase breakdown, allocations |
| Streaming | 1/16/64/256 chunks, mesh sizes up to 100k triangles, edits and unloads | creation/teardown/update cost, memory |
| Broad-phase lifecycle | 10k and 100k registered objects, mostly inactive/stationary and moving subsets | ms, candidate count, peak bytes |
| Persistent contacts | floor/wall slide, seams, many resting/moving pairs | per-frame cost, contact churn, residual error |
| Raycasts | sparse and dense scenes, nearest/any/all, picking | us, throughput, candidate count |

Cases include fixed total triangle counts with different distributions, large vs small meshes, disconnected pieces, large scene coordinates, repeated/shared assets, cold vs warm queries, different orientations, empty queries, and adversarial overlapping bounds. Separate mesh construction/acceleration build cost from query cost, per-step pose updates, contact publication and response. Use same machine, compiler, build flags, thread count and geometry; record commit and runner metadata. Release builds, warmups, multiple samples, median/P95/max, seeds, sample size, error and correctness. Run serially on hosted CI and repeat anomalous results; use an isolated runner for hard performance gates. Record memory and allocation count, not just time.

## Jolt reference

Jolt v5.3.0 is a useful external comparison, not the design authority. Arbitrary triangle mesh against triangle mesh is not supported by Jolt's ordinary shape cast. Use exact convex hull vs identical static mesh, and exact compound convex decomposition where it preserves geometry (e.g. a three-box U). Do not claim arbitrary concave equivalence or fabricate ratios. Cases that Jolt cannot represent exactly have Sparkle-only timing and independent correctness oracles. Separate closest linear cast from full physics; record differing contact tolerances, solver behavior, and whether both engines are single-threaded. Prior capsule-vs-voxel results were several times slower than Jolt and had variable high-load timings; PR #135 contact hints improved persistent contacts but not every workload. PR #136 is a reference experiment, not part of this branch. Existing results motivate a redesign, not proof that any algorithm choice wins.

Proposed goal: median Sparkle/Jolt <= 1.5x for equivalent workloads, with P95 and error also visible. For full engine budgets, a 60 Hz frame has 16.67 ms for everything, not just collision. Propose reviewing 2–4 ms typical collision budget and 8 ms stress budget at a workload agreed with maintainer; these are investigation targets, not accepted hard limits. Specify target hardware, expected object/triangle counts, animation complexity, update rate and allowed residual penetration before setting gates.

## Research and delivery sequence

After requirements approval, compare algorithms and data structures independently with identical fixtures. Candidate families include triangle intersection predicates, BVH traversal, continuous feature tests and conservative advancement; none is chosen. Compare accuracy and latency against independent oracles, then choose public API/architecture. Stage implementation with unit tests, engine integration, performance, ASan and visual regression. The teardown branch must first pass noncollision CI; collision-specific acceptance gates are restored in the new design, not removed permanently to obtain green builds.
