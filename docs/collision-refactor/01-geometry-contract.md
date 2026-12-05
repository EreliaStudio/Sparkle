# Geometry and query contract (draft)

## Representation

A mesh is a set of triangles with positions, indices, and orientation (winding). A mesh may be concave, open, hollow, disconnected, or closed; no convexity or watertightness assumption is permitted for a general surface. A cave or tunnel is free space, not filled by the bounds. Propose a collider made from one or more mesh instances with local transforms; how those instances are stored is an architecture decision.

Distinguish these geometric concepts:

| Concept | Proposed meaning |
|---|---|
| AABB overlap | Candidate only; not a collision |
| Surface contact | Two actual surfaces touch or intersect |
| Interior overlap | Two declared solids have intersecting interiors; requires a valid interior definition |
| Initial contact | Surfaces touch at t=0; not automatically blocking |
| Initial overlap | Previously invalid solid configuration or surface crossing; no fabricated penetration depth |
| Impact | First collision along the requested motion; normalized t in [0,1] |
| Unresolved | Query cannot establish a safe result; never convert silently to miss |

An enclosed mesh can be hollow in physical meaning even if its boundary is closed. A shell with no intersecting triangles does not imply a solid overlap. Example: a small closed object wholly inside a closed room, or wholly inside a filled block, has identical boundary-intersection results but different physical semantics. This is a key design question: should users explicitly declare Surface vs Solid, or should orientation plus topology define solid regions? Draft preference: allow open/two-sided surface meshes by default; enable solid containment only under a clear validated contract. Do not equate normal winding alone to volume ownership. Nested cavities, disconnected components and inconsistent orientation need explicit behavior.

## Normals and sidedness

Orientation is available and must transform correctly under rotations, nonuniform scaling and mirrored transforms. Decide whether an ordinary surface blocks from both sides, or only from its oriented front. Proposed default: two-sided geometric query; optional one-sided physical behavior after review. One-sided behavior must not cause invisible tunneling at seams or render backface-culling decisions to change collision. For closed solid meshes, outward winding should be validated or repaired explicitly, never guessed silently. At edges and vertices several valid contact normals may exist; report or select deterministically. Coplanar adjacent triangles must not introduce artificial physical ridges.

## Queries and motion

- Discrete: return surface-contact truth and optionally relevant contact features; distinguish broad-phase overlap from actual geometry.
- Ray: arbitrary origin and finite length, nearest/any/all; deterministic ties, side rules, source exclusion, layer/tag filters, entity/element identity. Ray from camera/cursor is convenience over the same query. Decide whether a ray starting inside a solid reports exit or immediate containment separately.
- Linear cast: source mesh at start pose plus displacement, static target or relative translation; earliest valid impact, distance, fraction, contact location(s), normals, source/target identities. Miss, initial contact and unresolved are explicit states.
- Angular/combined cast: rotation about a specified pivot, defined interpolation path and simultaneous translation, not just endpoint comparison. Full revolution and off-center pivot must not be reduced to identical start/end poses. Relative motion with both bodies rotating must be specified. Avoid false negatives and tunneling; bounded approximation may be acceptable only with a documented error/uncertainty bound.
- Movement: first blocking contact differs from first touching contact. Sliding, leaving a contact, and moving tangentially must not freeze an object. Multiple simultaneous contacts need a policy; no dependency on arbitrary enumeration order. A move of zero length must have defined initial-state behavior.

## Input and accuracy questions

Proposed explicit validation: invalid indices and nonfinite positions rejected; zero-area triangles and exact duplicates may be discarded only with documented rules; empty meshes inert; near-degenerate but valid features must not disappear merely because a tolerance is global. Decide whether non-manifold and self-intersecting meshes are accepted as surfaces and rejected as solids. Define scale/coordinate ranges, negative and zero scales, tolerance units, error bounds and precision relative to feature size. Numerical comparison tolerance, physical resting slop and primitive tessellation error are separate knobs. Never globally use 0.02 as the geometry epsilon.

Sphere/capsule conversion: compare mesh approximations at several resolutions (e.g. 20/80/320 triangles for an icosphere), with geometric error measured in world units. Decide whether inscribed approximations (possible undercoverage), circumscribed (possible early contact) or another policy is expected. Box conversion is exact using 12 triangles. Keep shape quality explicit, share immutable geometry, do not rebuild when only pose changes. Analytic fast paths remain research candidates, not required in the API.

## Decisions for maintainer

G1 surface/solid contract; G2 default sidedness; G3 primitive approximation and whether analytic paths are permitted; G4 permissible error and physical slop; G5 supported transforms and degenerates; G6 output contact data and deterministic ties; G7 exact versus bounded conservative angular CCD. All remain open until review.
