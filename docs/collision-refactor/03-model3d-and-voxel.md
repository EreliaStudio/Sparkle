# Articulated models and voxel environments (draft)

## Model3D — a primary use case

Sparkle already has Model3D blueprints, elements, attachment points, instance poses and animation. Preserve these independent capabilities. **G9 — Selected 2026-12-05:** offer a single-mesh `MeshCollider` and a model-aware `Model3DMeshCollider`. A voxel or other character may deliberately use one simplified whole-body collision mesh, independent of limb poses, or a more faithful articulated collider whose participating meshes follow model element transforms. Both use the same mesh-only narrow-phase and query contracts. **G9.1 — Selected 2026-12-05 (option B):** the caller supplies collision meshes explicitly for participating elements. The collision mesh can be a simplified proxy or explicitly reuse the element's actual geometry; visual geometry is never selected automatically. No mandatory automatic extraction or simplification of rendered meshes. **G9.2 — Approved 2026-12-05 (option B):** partial model coverage is allowed. Only explicitly bound elements contribute triangles to collision queries. Unbound elements remain part of the rendered model and pose hierarchy; bound descendants inherit their transforms normally. **G9.3 — Approved 2026-12-05 (option A):** ignore all collision pairs between elements of the same Model3DMeshCollider, including intentional overlap at joints and intersections during animation. External collisions remain eligible under ordinary filters; independent instances of the same blueprint are not self-collision pairs. No internal collision configuration is required initially. Element association, attachment binding and the ownership boundary for separately attached colliders remain open. The names identify intended component roles, not an approved class hierarchy or exact API. The user should not need to rebuild a collision mesh each animation frame when an element moves rigidly.

A character can have a torso, head, upper/lower limbs, weapon and equipment, each with a separate simplified triangle mesh in its own local space. The collision pose must correspond to the same committed model pose used for rendering and headless simulation, not a stale render snapshot. Distinguish root motion, joint motion and changes of an attached model. Pose evaluation includes entity ancestors, object roots, element transforms and joint/attachment transforms. Collision reports identify the entity and the actual element/attachment instance, even if names are duplicated across attached assemblies, and include a representative contact point and normal under G6. Triangle identifiers and exhaustive contact manifolds are not required in the standard public result. Pose change invalidation must affect only necessary parts where possible; preserve shared geometry and avoid per-frame full asset rebuilds.

| ID | Priority | Scenario | Expected behavior |
|---|---|---|---|
| MD01 | P0 | Model with several rigid elements and explicitly supplied collision meshes for a subset | Supplied collision meshes participate at associated elements' correct world poses; unbound elements contribute no geometry but retain their hierarchy role (G9.1/G9.2) |
| MD02 | P0 | Arm swings through a wall between animation samples | G7 conservative continuous angular/combined query catches blocking impact even when root is stationary; bounded early stop (G7.1 default 0.001 U spatial margin; articulated motion metric pending) or explicit unresolved |
| MD03 | P0 | Root translates while joint rotates | Compose both motions consistently |
| MD04 | P0 | Foot, hand or weapon passes through a narrow opening | True concave clearance, no root-AABB false collision |
| MD05 | P1 | Attached sword hits wall; detach/re-attach at runtime | Correct geometry identity, transform and removal |
| MD06 | P1 | Two model instances share blueprint, different animations | Shared immutable data, independent poses/contacts |
| MD07 | P0 | Arm intersects own torso; adjacent limbs overlap at joints | No internal collision response or internal contact reporting; external collisions remain eligible (G9.3) |
| MD08 | P1 | Two characters move/animate into each other | Both root and articulated motion considered |
| MD09 | P0 | Positively nonuniform scaled parent, rotated child, nested attachments | Correct composed affine geometry and normals (G5); mirrored or zero-scale parts explicitly unsupported |
| MD12 | P1 | Scale changes between animation poses | Apply scale discretely, refresh affected geometry/bounds and detect final surface intersections; no scale sweep (G5.1). Continuous articulated rotation with fixed local scale factors remains required. |
| MD10 | P1 | Animation clips, looping, abrupt pose change and blend | Continuous path declared; teleport semantics distinct |
| MD11 | P2 | Skeletal skinning with per-vertex deformation | Not the same problem as rigid articulated mesh motion; explicitly scope or defer |

Open decisions: Can animation be blocked, or only report its collisions? Does a blocking hand stop root motion, clamp a joint, or require the animation system to resolve it? Which exact path between animation keyframes is exposed? Which pose is authoritative during concurrent rendering? How are attachments with nested models identified across rebind? These need answers before selecting CCD or movement architecture.

## Voxel chunks

A chunk collision mesh can be generated from the same geometry used for depth/shadows when semantically appropriate; rendering transparency, decorative noncollidable geometry and gameplay collision may require different selection. Preserve exact boundary and winding, holes and overhangs. Under G8, the collision subsystem does not automatically simplify or repair the chunk mesh; any explicit mesher-side optimization must preserve the intended collision surface and winding. A chunk is often a static surface during a query, but chunks are streamed, regenerated, edited and removed. Adjacent chunk faces may be culled or temporarily present; define missing-neighbor policy and publication consistency. Under approved G1, each chunk is a set of oriented surfaces and need not be watertight. No solid containment inference is performed. Under G2, chunk surface normals must face the intended free space (including cave interiors); an incorrect winding reverses blocking. At chunk seams, ensure valid front-side motion is not missed and internal faces do not create unintended obstacles. Support chunks with no occupied cells and with disconnected islands. No separate ChunkCollider algorithm is mandated.

| ID | Priority | Scenario | Expected behavior |
|---|---|---|---|
| VX01 | P0 | Flat floor and walls built by production mesher | Same geometry as the approved collision asset |
| VX02 | P0 | Tunnel/cave, arch, stair or slope, ceiling, multiple openings | Preserve traversable space and actual triangles |
| VX03 | P0 | Move across two adjacent chunk seams | No false obstruction or fall-through from internal shared faces |
| VX04 | P0 | Chunk edited, inserted, removed or rebound | Correct bounds and geometry after committed publication; no stale contact |
| VX05 | P1 | Missing neighbor loads while object stands at boundary | Explicit behavior; atomic/consistent replacement where required |
| VX06 | P1 | Very large mesh, sparse islands, densely packed surface | Measure candidate counts, memory and latency; correct nearest impact |
| VX07 | P1 | Moving articulated character crosses chunk boundaries | Correct per-element results and continuous motion |
| VX08 | P1 | Noncollidable transparent/decorative voxels | Explicit asset selection; no inferred render-material rule |
| VX09 | P1 | Voxel edit causes initial overlap | Defined recovery or explicit failure, not arbitrary ejection |
| VX10 | P2 | Entire chunk moves/rotates as a rigid body | If supported, same mesh contract; not assumed necessary for streaming |

Review whether a single broad-phase world should index each chunk, model instance or each part; determine from usage and benchmarks, not from prior design. Geometry reuse and event-driven invalidation are desired properties, not mandates for a specific data structure.
