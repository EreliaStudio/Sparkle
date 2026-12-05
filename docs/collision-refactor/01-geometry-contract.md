# Geometry and query contract (draft)

## Representation — G1 approved 2026-12-05

A collider represents only oriented triangle surfaces (option A, approved for the initial version). A mesh is a set of triangles with positions, indices, and orientation (winding). Orientation is retained for contact normals and the approved one-sided physical collision policy; it does not define a solid interior. A mesh may be concave, open, hollow, disconnected, or closed; no convexity or watertightness assumption is permitted for a general surface. A cave or tunnel is free space, not filled by the bounds. Propose a collider made from one or more mesh instances with local transforms; how those instances are stored is an architecture decision.

Distinguish these geometric concepts:

| Concept | Proposed meaning |
|---|---|
| AABB overlap | Candidate only; not a collision |
| Surface contact | Two actual surfaces touch or intersect |
| Complete containment without surface contact | No collision; solid membership is not queried |
| Initial contact | Surfaces touch at t=0; not automatically blocking |
| Initial overlap | Surfaces already cross at t=0; distinguish from touching where possible; no fabricated solid penetration depth |
| Impact | First collision along the requested motion; normalized t in [0,1] |
| Unresolved | Query cannot establish a safe result; never convert silently to miss |

There is no solid/volume mode in this initial contract. A mesh entirely contained in another without surface intersection is a miss, including after a teleport or spawn. Open surfaces, closed shells, cavities and disconnected surfaces use the same representation. No watertightness or point-in-volume test is required. The system must still detect surface crossings along continuous trajectories and support physical blocking and sliding (subject to the sidedness and motion contracts). Discrete intersection alone cannot prevent tunneling. Initial surface crossings can be detected; a unique escape direction or penetration depth is not guaranteed. A future independent containment query is possible but explicitly deferred.

## Normals and sidedness — G2 physical policy approved 2026-12-05

Triangles are one-sided for physical blocking. The normal derived from authored winding points to the front side. An approaching feature from the front can be blocked; a back-to-front crossing of an isolated oriented surface is not blocked by that surface alone. Tangential motion and separation must not be blocked merely because contact exists. A reversed triangle intentionally reverses its blocking side. Correct winding is the asset author's responsibility; do not silently make faces two-sided or infer a solid interior. A wall that must block from both directions needs appropriate oppositely oriented surfaces.

The raw geometric surface-intersection predicate remains distinct from directional physical blocking: an intersection at a static pose does not by itself establish the motion direction or a valid response. For mesh/mesh continuous collision, consider both objects' feature roles and relative trajectories; a face-only test must not incorrectly discard edge/edge or moving-face impacts. Exact edge/vertex/coplanar/initial-crossing policies and handling of simultaneous opposing constraints require review. Correctly transform winding/normals, including mirrored transforms if supported. Coplanar adjacent triangles must not introduce artificial physical ridges. G2.1 (approved 2026-12-05): raycasts are front-face-only, consistently for nearest/any/all and camera picking. For a nondegenerate face crossing, a ray is eligible only when its direction has negative dot product with the oriented face normal. Back-face crossings are ignored, including exit crossings from an outward-oriented closed shell. No two-sided option is required in the initial version. Coplanar rays, exact boundary hits, origin-on-surface and zero-length behavior remain to be specified. No algorithm or performance gain is asserted by G2.

## Queries and motion

- Discrete: return surface-contact truth and optionally relevant contact features; distinguish broad-phase overlap from actual geometry.
- Ray: arbitrary origin and finite length, nearest/any/all; deterministic ties, front-face-only intersections, source exclusion, layer/tag filters, entity/element identity. Ray from camera/cursor is convenience over the same query. A ray origin inside a closed shell does not by itself constitute a hit; report actual surface intersections from the front side only; an outward-oriented closed convex shell does not report its exit face to a ray originating strictly inside it.
- Linear cast: source mesh at start pose plus displacement, static target or relative translation; earliest valid impact, distance, fraction, contact location(s), normals, source/target identities. Miss, initial contact and unresolved are explicit states.
- Angular/combined cast: rotation about a specified pivot, defined interpolation path and simultaneous translation, not just endpoint comparison. Full revolution and off-center pivot must not be reduced to identical start/end poses. Relative motion with both bodies rotating must be specified. Avoid false negatives and tunneling; bounded approximation may be acceptable only with a documented error/uncertainty bound.
- Movement: first blocking contact differs from first touching contact. Sliding, leaving a contact, and moving tangentially must not freeze an object. Multiple simultaneous contacts need a policy; no dependency on arbitrary enumeration order. A move of zero length must have defined initial-state behavior.

## Input and accuracy questions

Proposed explicit validation: invalid indices and nonfinite positions rejected; zero-area triangles and exact duplicates may be discarded only with documented rules; empty meshes inert; near-degenerate but valid features must not disappear merely because a tolerance is global. Decide whether non-manifold and self-intersecting meshes are accepted as surfaces. Define scale/coordinate ranges, negative and zero scales, tolerance units, error bounds and precision relative to feature size. Engine coordinates and transformations remain floating point; a global fixed-point grid was considered and rejected. Internal conservative BVH quantization may be benchmarked without changing the public coordinate model. Numerical comparison tolerance, physical resting slop and primitive tessellation error are separate knobs. Never globally use 0.02 as the geometry epsilon.

## Physical response tolerance — G4 approved 2026-12-05

Use a fixed physical penetration tolerance in the initial version, not a user-configurable parameter. The working value is 0.02 U, as proposed in the review; verify this value against representative object sizes and motion tests. This is an upper target for residual penetration at resolvable blocking contacts, not an instruction to deliberately move objects into obstacles. Contact detection, raycasts and time of impact remain governed by their own numerical accuracy contract; a narrow obstacle must not be skipped simply because its thickness is below the physical tolerance. For oriented surfaces without solid semantics, measure residual penetration locally along the blocking contact normal where defined, not as a global solid overlap depth. If a valid correction cannot be established, report unresolved rather than claiming the tolerance is satisfied. Numerical predicate precision, CCD error bounds, contact persistence and tessellation error remain separate decisions.

## Primitive representation — G3 approved 2026-12-05

Oriented triangle meshes are the sole collision geometry representation in the initial version, including internally. Primitive generators (box, sphere, capsule, etc.) produce ordinary meshes with consistent winding. No specialized primitive colliders, analytic sphere/capsule intersection paths, or implicit reconstruction of analytic shapes are required or permitted in this initial scope. Raycasts, discrete contact, casts and motion use the same mesh geometry pipeline regardless of its origin. Optimizations applicable to general meshes remain eligible for investigation. The actual generated triangles define the collidable surface, not the ideal mathematical primitive. A box can be represented exactly with twelve triangles; sphere/capsule geometry is approximated. Tessellation resolution, inscribed versus circumscribed approximation and geometric error budgets remain open. Shared immutable geometry and pose-only updates are desired; the implementation architecture is not selected. Future analytic shortcuts would require a separately approved contract change.

## Decisions for maintainer

G1 — **Approved (2026-12-05):** oriented surfaces only for the initial version; no solid containment. G2 — **Approved for physical blocking (2026-12-05):** one-sided oriented triangles; G2.1 approved: front-face-only raycasts; detailed feature rules pending; G3 — **Approved (2026-12-05):** mesh-only representation and pipeline, no analytic primitive paths; tessellation quality pending; G4 — **Approved (2026-12-05):** fixed physical residual penetration tolerance, working value 0.02 U; numerical/CCD error bounds pending; G5 supported transforms and degenerates; G6 output contact data and deterministic ties; G7 exact versus bounded conservative angular CCD. G3 tessellation details, G4 numeric error bounds and tolerance validation, G5–G7 and G2 boundary/feature details remain open until review.
