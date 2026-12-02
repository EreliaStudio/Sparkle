# Raycasting and camera picking — initial implementation plan (SPK-46)

Stacked on PR #121 at d0221ba. Do not merge this work before its collision dependency is merged and the combined branch is validated.

## Separation of responsibilities

- Geometry: finite ray queries in world-distance units, ray/AABB slab intervals and exact shape intersection algorithms, independent of rendering.
- EngineHeadless: read-only scene queries over the existing dynamic BVH. Add ray traversal using node intervals, layer/tag pruning and nearest-hit pruning. Do not add another spatial index or dispatch collision events from a ray query.
- Collider: reuse the existing ContactShape collection (shape, affine transform, bounds and CollisionParticipant) for exact queries, including Model3DCollider elements. Keep collection internal; do not introduce testing-only public methods.
- Mesh: traverse the existing shared local MeshBVH without rebuilding it. Use local ray coordinates when invertible, preserving the original ray parameter under affine transforms; consider world-space transformed bounds and triangle fallback for singular transforms. Never treat triangle AABB candidates as hits.
- Camera/UI: use the existing Camera3D/CameraComponent3D and EngineView camera snapshot. Convert a pointer in the displayed EngineWidget/view rectangle to the near/far points of a world ray, accounting for viewport origin, size, image scaling and coordinate conventions. Reject clicks outside the view. Support perspective and orthographic cameras. Keep camera conversion independent of collider selection.

## Proposed query contract (review before freezing public API)

A ray has an origin and a normalized direction, with a finite nonnegative maximum distance per query. The mathematical ray/AABB interval is closed and clipped to the query range; it is not an exact surface hit. The first increment is Ray and slab intersection with headless tests.

Expose closest, any and all exact hits with layer/tag and owner exclusion; choose a small API consistent with existing visitors. A hit should carry CollisionParticipant identity, point, distance and geometric normal where defined. Define borrowed-pointer lifetime explicitly. Stable nearest selection and all-hit ordering must not depend on BVH traversal order. Decide whether all hits are per geometry or per surface crossing; do not silently collapse model elements. Clarify rays starting inside solid primitives versus mesh surfaces, tangency, coplanar/degenerate geometry, and singular transforms before implementation of these semantics. Bounds-only custom colliders must not become exact hits.

Use analytic ray/box, ray/sphere and ray/capsule tests under invertible transforms; transform normals by inverse transpose, preserve distances under nonuniform scale, and define singular-transform behavior. Use a robust two-sided triangle intersection for meshes and existing mesh acceleration for candidate pruning. No movement, collision response or separate picking system.

## Validation

Headless: finite ranges, parallel directions, origins inside bounds, tangency, false positives, each shape, affine cases, filtered/inactive colliders, nearest vs arbitrary traversal order, model element identity, mesh acceleration vs exhaustive triangles. Graphics: perspective/orthographic picking and viewport offsets, resized/scaled views, overlapping objects, click misses, voxel gaps. Golden references require maintainer approval. Full CI must run on the final rebased branch. Broader overlap and line-of-sight coverage in SPK-46 remain outstanding.

## Implementation increment

Ray now supports an explicit finite length. EngineHeadless provides closest/any/all exact hits, with category filtering and optional owner exclusion, reusing the indexed BVH and collider shapes. All returns one nearest surface crossing per geometry, ordered by distance then participant identity. Inside primitives report the first forward surface crossing. Mesh raycasts use the existing acceleration, two-sided triangles and coplanar clipping. Singular primitive transforms and world-space collapsed triangles are currently skipped; numerical edge cases need validation. Closest queries prune within a mesh, not globally by nearest distance. Camera3D::ray converts a top-left pixel to a near-to-far ray; EngineView::pick and EngineWidget::pick expose current-camera picking. Widget pixels are local, not window coordinates. Presented-frame provenance, voxel cell identity, overlap queries, line-of-sight policy, graphical goldens and full CI remain outstanding. No new collision events or secondary index.
