# Sparkle — Collision refactor: scope and review gate

Status: requirements draft, not an approved architecture. Branch `v0.1.5-collisionRefactor` starts at `V0.1.5` commit `25de28d3514c46b9d52f10cea4d8bff1671b261a` (merged #135). The former collision implementation and its tests are removed on this branch only. References: [baseline](https://github.com/EreliaStudio/Sparkle/tree/25de28d3514c46b9d52f10cea4d8bff1671b261a), [#134 Jolt comparison](https://github.com/EreliaStudio/Sparkle/pull/134), [#135 optimizations](https://github.com/EreliaStudio/Sparkle/pull/135), [#136 experiment](https://github.com/EreliaStudio/Sparkle/pull/136). The old tests and accepted GIFs remain reference material, not proof that the old design should survive.

## Goal

A collision and spatial-interaction system designed primarily for oriented triangle meshes, including arbitrary concave surfaces, voxel chunk boundaries and animated articulated models. A collision mesh may differ from the visual mesh. A chunk's baked depth mesh is a natural starting point, not a requirement that every render surface is collidable. Preserve holes and concavity; never silently replace a mesh with its convex hull. Correctness first, then measurable performance, then implementation simplicity.

The initial version uses exactly one collision geometry representation: oriented triangle meshes. Box, sphere, capsule and other convenience shapes are mesh generators, not specialized collision geometries. Curved shapes are approximated by their generated triangles; tessellation quality remains to be specified. No algorithm, BVH layout, SIMD width, numerical epsilon, class hierarchy, public API or solver is selected in this requirements phase.

## Validated decisions

- **G1 — Surface-only geometry (initial version): approved 2026-12-05.** Colliders represent oriented triangle surfaces, with no solid containment classification. Continuous collision detection and blocking/sliding are still required. A completely contained mesh with no surface contact is not a collision; deep overlap recovery is limited to information available from the surfaces. A separate volume query may be considered later, without changing this initial contract. 

- **G2 — One-sided physical collision: approved 2026-12-05.** Triangle winding is authoritative; the front side is the blocking side. Incorrect orientation is an asset-authoring issue. Raycasts also use front-face-only intersections (G2.1, approved 2026-12-05). Edge/contact classification details remain open.
- **Numeric representation:** global fixed-point/spatial-grid conversion is abandoned; retain floating-point engine coordinates. Internal conservative BVH quantization may be evaluated independently, without a public coordinate grid. No numeric kernel is selected yet.

- **G3 — Mesh-only collision representation: approved 2026-12-05.** No specialized primitive colliders or analytic primitive collision paths in the initial version. All queries operate on the same triangle mesh contract. Any future specialized paths require a separate reviewed decision.

- **G4 — Fixed physical penetration tolerance: approved 2026-12-05.** The initial physical response may leave a small residual penetration; the proposed fixed value is 0.02 world units (U), to be confirmed through validation. This is not a geometric intersection epsilon or an allowance for tunneling.

- **G5 — Supported transforms: approved 2026-12-05.** Translation, rotation, positive uniform and nonuniform scaling are supported. Negative and zero scale are outside the initial collision contract. **G5.1 — Approved 2026-12-05:** scale changes are discrete geometry updates; no continuous scale cast in the initial version.

- **G6 — Contact-level collision result: approved 2026-12-05.** Return the participating entities and model elements, a representative contact point and normal, and first impact time/fraction and travel distance for motion queries where defined. No mandatory triangle identifiers or exhaustive simultaneous-contact list in each public result. Internal resolution may still need multiple constraints.

- **G7 — Conservative continuous collision detection: approved 2026-12-05.** An early stop is acceptable within an explicitly bounded error; missed blocking impacts are not acceptable. **G7.1 — Approved 2026-12-05:** maximum spatial early-stop margin defaults to 0.001 U, centralized in a named source-code constant to allow fine tuning. Its precise rotational/relative-motion metric remains to be specified. **G7.2 — Selected 2026-12-05:** collision algorithms are independent of frame/time budgets; continue until a valid result is established, rather than truncating a query because of elapsed time. Numerical failures remain explicit; their recovery policy is not yet approved. No particular CCD algorithm is selected.

- **G8 — Trusted mesh input: approved 2026-12-05 (option A).** The collision system consumes the mesh provided by the caller without mandatory geometric validation, repair, welding or simplification. Valid geometry and correct orientation are the caller's responsibility. Building acceleration structures and caching derived data remain permitted; independent explicit mesh-generation/optimization tools are unaffected.

- **G9 — Two geometry representations: selected 2026-12-05.** A single mesh follows an entity pose; articulated model geometry follows Model3D elements. The earlier component names `MeshCollider` and `Model3DMeshCollider` are superseded by the purpose-specific component decision G9.5. The two representations can coexist on the same character, including voxel models (G9.4). Both use the same triangle mesh collision algorithms (G3); **G9.1 — Selected 2026-12-05:** collision meshes are supplied explicitly for participating Model3D elements, with no automatic visual-mesh fallback. **G9.2 — Approved 2026-12-05:** partial coverage is supported; elements without an explicitly assigned collision mesh are noncollidable. **G9.3 — Approved 2026-12-05:** ignore collisions between elements belonging to the same articulated collider; self-collision is not supported in the initial version. **G9.4 — Approved direction 2026-12-05:** distinguish movement-blocking geometry (a simple global mesh, e.g. a triangulated capsule) from detailed interaction geometry (explicit meshes following model elements). Movement resolution uses the former; picking and precise contact queries use the latter. An animated limb's contact does not block or modify animation or root movement. Both purposes use the common mesh geometry algorithms. **G9.5 — Selected 2026-12-05:** two distinct ECS components, `PhysicCollider` for physical movement/blocking and `InteractableCollider` for picking and precise interaction queries. Component role selects the query domain; no separate CollisionUsage enum or special-purpose layer/tag convention is required. Existing entity layers/tags remain available for filtering within each domain. Both components use the common triangle-mesh collision pipeline. Which geometry representations each component accepts, sharing/lifetime, binding, defaults and detailed swept-query scheduling remain to be reviewed.

## Proposed scope

- First-class: mesh registration, broad-phase candidates, discrete contact, nearest/all/any raycast, picking, closest linear shape cast, angular and combined continuous motion, contact lifecycle, movement of two or more bodies using their movement geometry, articulated contact queries, voxel streaming.
- The system must work headless and through the rendered engine; collision does not depend on OpenGL.
- ECS scene integration, hierarchical transforms, scene isolation, filters/layers/tags, safe detach/rebind and a consistent view of each pose.
- Physical movement initially focuses on nonpenetration, blocking and sliding of intended movement, rather than a full rigid-body simulator. Gravity, inertia, friction, restitution, joints, deformable bodies and character stepping are not assumed as part of the first implementation. Triggers are a distinct behavior, to be specified separately.
- General geometry, mesh optimization, voxel meshing, generic BVH, rays, transforms, model animation, rendering and shared worker services remain independent building blocks. Their existence does not preselect the new collision algorithms.

## Review sequence

1. Approve representation and semantics in [01-geometry-contract](01-geometry-contract.md).
2. Review [02-use-cases](02-use-cases.md) case by case, especially contact versus overlap and motion.
3. Review [03-model3d-and-voxel](03-model3d-and-voxel.md) for hierarchical/streaming behavior.
4. Approve measurable acceptance criteria in [04-validation-and-performance](04-validation-and-performance.md).
5. Only then investigate algorithms, prototype alternatives, measure them on the agreed cases, and review architecture before production implementation.

No replacement collision implementation is authorized by this document. The branch intentionally lacks collision APIs and is not merge-ready until the feature is reconstructed and validated. Preserve old branch history as an experimental reference; do not merge legacy work into this redesign.
