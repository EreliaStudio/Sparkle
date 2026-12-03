# Shape casting and contact geometry

## Contract and algorithms

Shape casting is a read-only translational continuous query over a fixed world affine transform. It does not update transforms, registration, contact notifications, or physics. BVH and mesh BVH ownership are unchanged.

* Convex distance uses affine support and GJK simplex face reduction, retaining barycentric weights for paired witnesses. The simplex distance is an upper bound and the support plane provides a lower bound. Conservative advancement may use a valid positive lower bound even when the distance interval has not fully converged. It never advances on an unproven separation.
* Similarity-transformed spheres have an analytic sphere/sphere sweep. World spheres against axis-aligned affine boxes use a piecewise quadratic center-to-box distance sweep, including edge/vertex tangency, zero motion and initial overlap. Axis-aligned similarity capsules with boxes, spheres or other axis-aligned capsules are solved by the same quadratic interval method on the Minkowski sum of their rectangular cores and combined rounding radius. Separated rounded-core distances are computed exactly with paired nearest core points and radius offsets. Rotated or general affine primitives still use GJK/EPA. Reverse-frame queries preserve world witnesses and normals.
* Other convex initial overlaps use EPA: strictly enclosing tetrahedron, oriented faces, support-plane expansion and a bounded gap. Seed support includes the GJK simplex and sampled directions. Penetration depth is a minimum translation estimate; the normal points from obstacle toward mover, and the witness difference is opposed to that normal for initial penetration. Touching configurations have depth zero within tolerance. Ambiguous seed/iteration exhaustion returns NonConvergent rather than inventing depth.
* Primitive/mesh uses the existing immutable MeshBVH and actual triangle support. Nonconvergent similarity capsule/triangle casts fall back to exact segment/triangle closest features and a bracketed convex distance minimization followed by first-contact bisection; a near-tangent miss requires a positive separation bound. The voxel-stair height sweep is also covered headlessly against independent solid-column entry times. Mesh/mesh traverses both trees against swept bounds and clips the projected time intervals using continuous SAT (triangle normals, edge cross products and in-plane axes); collapsed world triangles use support-based fallback. Mesh queries use surface semantics, not closed-volume containment, and do not provide a global solid penetration depth. Mesh distance remains unsupported. Degenerate source triangles are skipped by the existing mesh traversal.
* Contact tolerance is 1e-7 world units; convex distance interval convergence tolerance is 1e-10. Finite precision and iteration limits remain observable through NonConvergent. Impact normals may be estimates of the last separating plane; witnesses and normals need not be unique. No manifold, rotation during sweep, rigidbody response or character controller.

## API

```cpp
auto report = spk::services(&engine)->shapeCast.lock()->cast(spk::CollisionGeometry::Sphere{{}, 0.5f},
    spk::Matrix4x4::identity(), {10, 0, 0});
auto all = spk::services(&engine)->shapeCast.lock()->all(capsuleCollider, {0, -5, 0}, filter, &owner);
auto any = spk::services(&engine)->shapeCast.lock()->any(boxCollider, {4, 0, 0});
```

Reports contain hits and unresolved candidate pairs separately. Closest shortens subsequent per-candidate swept bounds using its current best time (the existing engine broad-phase traversal itself is unchanged), and cannot prove closest if unresolved pairs remain. Any returns Hit, Miss or Indeterminate and stops at first definite hit without exposing traversal-dependent identity. All and closest sort by time and stable participant identity. The collider overload excludes the collider itself; pass owner exclusion explicitly to exclude its sibling colliders. Participants are borrowed until next ECS edit. No parallel live mutation.

## Regression and performance

Tests include independent rounded-core distance and sweep oracles for all ordered primitive pairs, independent planar and full 15-axis 3D affine box SAT for continuous and discrete contacts, deterministic randomized cases, translation/rotation/scale invariance, repeated queries, penetration correction, unsupported bounds-only queries, ECS lifecycle, custom concave openings and winding, mesh seams, voxel rebinding, composite source identities, analytic primitive pairs, grazing ThinWall reproduction, EPA depth/witness/normal, sheared boxes, degeneracies and scale, coplanar and transverse mesh sweeps, filtering and stable identity, live articulated transforms, voxel mesher depth geometry with an opening, and seeded sphere cross-section comparisons.

Release baselines from CI run 47050859187 (commit 344da38, before EPA and analytic sphere/box fixes):

| Scenario | Linux Release | Windows Release | Provisional regression ceiling |
| --- | ---: | ---: | ---: |
| 100k sparse, closest | 1.19 us | 1.84 us | 25 us |
| 100k sparse, any | 0.70 us | 0.81 us | 25 us |
| 100k sparse, all | 0.83 us | 1.06 us | 25 us |
| 1k dense, closest | 98.1 us | 104.2 us | 2 ms |
| 1k dense, any | 0.74 us | 1.06 us | 25 us |
| 1k dense, all | 680.8 us | 628.9 us | 10 ms |
| 100k triangle mesh, closest | 37.2 us | 43.5 us | 1.5 ms |

These are mean query timings, not worst-case real-time guarantees. Construction was 26.9/28.7 s for 100k entities; that is separate from cast time and should be investigated as an ECS/BVH registration concern. Budgets have deliberate runner-variance headroom and are applied only in Release; penetration measurements need a fresh baseline. The dedicated allocation-interception benchmark now measures query allocations, allocated bytes, and peak transient live bytes for closest/all/any, EPA, and prepared mesh queries. It asserts allocation accounting and release invariants; numerical memory ceilings await measured baselines. Additional timing cases report mean, P95, P99 and maximum, covering filtered sparse scenes up to 100k leaves, dense mesh pairs, moving composites, articulated poses and voxel terrain. No per-query timing instrumentation is added to nominal engine code.

## Optional Graphics preview

ShapeCastRenderer binds a standalone shape, world transform, requested translation and production Result. Blue initial outline/permitted path, muted destination wireframe, red impact, yellow witness markers, green available normal, orange unresolved trajectory. It reuses Primitive3D and the ray fragment shader, with no collision algorithm in Graphics. Golden fixtures keep obstacles gray throughout each animation; the cast renderer alone communicates the result through impact, witness and normal overlays. The camera has been rotated 90 degrees left around the original target to reveal the approaching side of obstacles, except in articulated scenes which retain the original viewpoint. Obstacles use the production ColorMesh3DRenderer with a neutral ambient fill and an actual directional light in the engine scene; their gray base material is constant. All previously approved views require renewed approval after this intentional visual change. Nine approved references were imported byte-for-byte from run 46992766361; run 47050859187 confirmed those nine match in both build configurations. There are 25 shape-cast Golden scenarios and additional discrete collision Golden cases. ThinWall and all new cases require fresh generated references and explicit maintainer approval. Earlier capsule GIFs must also be compared after the analytic rounded-core correction. No new references are imported in the coverage pass. Do not mask an unresolved query with a reference image.

## Validation state

The corrective increment is on PR #125. All new code must pass CI; Golden references generated after the algorithm change require review if pixels differ. No merge or automatic acceptance of new actual images.
