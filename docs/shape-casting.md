# Shape casting — first implementation increment (unvalidated)

Base: 73eb19462266a763698dbdee964a8e17aeca8ba5. This is a draft increment, not a completed feature.

## Algorithm and contract

Reuse affine support and the existing GJK simplex face reduction, retaining barycentric weights for paired witness points. Convex separation is bounded by the simplex distance (upper) and support-plane distance (lower). Conservative advancement uses the latter, not fixed sampling or AABB impacts. Motion is translation only. Triangle mesh targets use the existing immutable MeshBVH and actual triangle support; reverse primitive/mesh queries exchange frames and witnesses. Mesh/mesh swept surface intersection remains unsupported. Meshes represent surfaces and do not imply closed-volume containment. Existing degenerate source triangles are skipped by the existing mesh traversal. Numerical near-contact tolerance is 1e-7 world units; distance convergence tolerance is 1e-10, both provisional and require scale/grazing validation. Iteration exhaustion or stalled convergence is reported as NonConvergent, never converted into a miss. InitialContact includes initial tangency and overlap; depth and normal are not reported for this case. Uniform similarity sphere pairs now use an analytic sweep with exact initial overlap classification, penetration depth and separation normal when centers differ. Other convex pairs still do not provide penetration depth or distinguish initial tangency from overlap. No EPA or manifold yet. Subsequent hit normals are estimates from the last separating plane, not unique normals; witness points may be nonunique.

## API

```cpp
auto report = engine.shapeCast(spk::CollisionGeometry::Sphere{{}, 0.5f},
    spk::Matrix4x4::identity(), {10, 0, 0});
auto all = engine.shapeCastAll(capsuleCollider, {0, -5, 0}, filter, &owner);
auto any = engine.shapeCastAny(boxCollider, {4, 0, 0});
```

Reports contain hits and unresolved candidate pairs separately. Closest shortens subsequent per-candidate swept bounds using its current best time (the existing engine broad-phase traversal itself is unchanged), and cannot prove closest if unresolved pairs remain. Any returns a deterministic existence status (Hit, Miss, Indeterminate) and stops at first definite hit without exposing traversal-dependent identity. All and closest sort by time and stable participant identity. The collider overload excludes the collider itself; pass owner exclusion explicitly to exclude its sibling colliders. Casts do not change transforms, BVH membership or contact notifications. Participants are borrowed until next ECS edit. No parallel live mutation. No physics.

## Remaining

Additional independent numerical oracles beyond seeded sphere cross-sections, general penetration depth, normal accuracy, mesh/mesh decision, branch-level closest traversal pruning, allocation measurement, remaining integration matrix, measured benchmark results, graphical validation, Golden GIF approval and complete CI. No expected GIF changes. No local build was available when drafting this increment.

## Optional Graphics preview

`ShapeCastRenderer` binds a standalone shape, its world transform, requested translation and a production `ShapeCasting::Result`. It batches colored line geometry: blue initial shape and permitted path, muted destination wireframe, red impact shape, yellow witness markers, green available normal, orange unresolved trajectory. It reuses Primitive3D tessellation and the ray fragment shader; no collision logic in Graphics. The requested destination is wireframe rather than translucent solid geometry. Golden fixtures use engine results to color obstacles gray, orange for broad-phase only, and red for exact hit. Ten draft Golden scenarios require CI generation and explicit approval; no expected references are added.
