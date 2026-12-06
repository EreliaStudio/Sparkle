# Articulated models and voxel environments (draft)

> **Current architecture override (G11.3):** the generic single-geometry Collider, multiple Colliders per Entity and predicate-driven consumers supersede all earlier fixed physics/interaction role, dual-mesh, two-entry limit and Collider-owned physics predicate descriptions. Earlier statements are retained as decision history where incompatible. Geometry, CCD, layers/tags union, channels and other compatible requirements remain in force.

## Model3D — a primary use case

Sparkle already has Model3D blueprints, elements, attachment points, instance poses and animation. Preserve these independent capabilities. **G9 — Selected 2026-12-05:** support single-mesh and model-aware articulated geometry representations. The earlier separate-component proposals are superseded by revised G9.5: one Collider with independently optional physics and interaction geometry (G11.1). A voxel or other character may carry one Collider with a simplified whole-body movement mesh, independent of limb poses, and optional more faithful articulated interaction geometry whose participating meshes follow model element transforms. Both use the same mesh-only narrow-phase and query contracts. **G9.1 — Selected 2026-12-05 (option B):** the caller supplies collision meshes explicitly for participating elements. The collision mesh can be a simplified proxy or explicitly reuse the element's actual geometry; visual geometry is never selected automatically. No mandatory automatic extraction or simplification of rendered meshes. **G9.2 — Approved 2026-12-05 (option B):** partial model coverage is allowed. Only explicitly bound elements contribute triangles to collision queries. Unbound elements remain part of the rendered model and pose hierarchy; bound descendants inherit their transforms normally. **G9.3 — Approved 2026-12-05 (option A):** ignore all collision pairs between elements of the same articulated collider, including intentional overlap at joints and intersections during animation. External collisions remain eligible under ordinary filters; independent instances of the same blueprint are not self-collision pairs. No internal collision configuration is required initially. Element association, attachment binding and the ownership boundary for separately attached colliders remain open. The geometry representations do not prescribe a class hierarchy or exact API. The user should not need to rebuild a collision mesh each animation frame when an element moves rigidly.

A character can have a torso, head, upper/lower limbs, weapon and equipment, each with a separate simplified triangle mesh in its own local space. The collision pose must correspond to the same committed model pose used for rendering and headless simulation, not a stale render snapshot. Distinguish root motion, joint motion and changes of an attached model. Pose evaluation includes entity ancestors, object roots, element transforms and joint/attachment transforms. Collision reports identify the entity and the actual element/attachment instance, even if names are duplicated across attached assemblies, and include a representative contact point and normal under G6. Triangle identifiers and exhaustive contact manifolds are not required in the standard public result. Pose change invalidation must affect only necessary parts where possible; preserve shared geometry and avoid per-frame full asset rebuilds.

| ID | Priority | Scenario | Expected behavior |
|---|---|---|---|
| MD01 | P0 | Model with several rigid elements and explicitly supplied collision meshes for a subset | Supplied collision meshes participate at associated elements' correct world poses; unbound elements contribute no geometry but retain their hierarchy role (G9.1/G9.2) |
| MD02 | P0 | Arm swings through a wall while root is stationary | Animation continues unchanged. Explicit detailed contact query reports the actual limb at a pose with surface contact. Explicit swept query detects intermediate contact under G7; no physical stop is applied. No automatic interaction contact reporting (G9.8). |
| MD03 | P0 | Root translates while joint rotates | Root movement resolved using global movement mesh; detailed queries compose committed root and joint poses consistently without feeding constraints back into animation or movement |
| MD04 | P0 | Foot, hand or weapon passes through a narrow opening | Detailed queries respect actual element geometry and concave clearance; movement depends only on the global movement mesh |
| MD05 | P1 | Attached sword hits wall; detach/re-attach at runtime | Correct geometry identity, transform and removal |
| MD06 | P1 | Two model instances share blueprint, different animations | Shared immutable data, independent poses/contacts |
| MD07 | P0 | Arm intersects own torso; adjacent limbs overlap at joints | No internal collision response or internal contact reporting; external collisions remain eligible (G9.3) |
| MD08 | P1 | Two characters move/animate into each other | Resolve relative root movement against global movement meshes; detailed queries identify actual element contacts without physical response |
| MD09 | P0 | Positively nonuniform scaled parent, rotated child, nested attachments | Correct composed affine geometry and normals (G5); mirrored or zero-scale parts explicitly unsupported |
| MD12 | P1 | Scale changes between animation poses | Apply scale discretely and refresh affected geometry/bounds; explicit queries detect final surface intersections, with no scale sweep (G5.1/G9.8). Explicit continuous articulated queries with fixed local scale factors retain G7 accuracy. |
| MD10 | P1 | Animation clips, looping, abrupt pose change and blend | Continuous path declared; teleport semantics distinct |
| MD11 | P2 | Skeletal skinning with per-vertex deformation | Not the same problem as rigid articulated mesh motion; explicitly scope or defer |

Open decisions: How does Collider reference its Model3D instance and its blueprint-defined interaction bindings (G9.10)? How is geometry lifetime managed when both domains use the same surface? Which exact path between animation keyframes is exposed? Which pose is authoritative during concurrent rendering? How are attachments with nested models identified across rebind? These need answers before selecting CCD or movement architecture.

## G9.4 — Separate movement and interaction geometry (approved direction 2026-12-05)

A character's global movement mesh can be a triangulated capsule or another caller-provided simplified mesh. It controls root movement, blocking and sliding. Explicit per-element meshes represent detailed contact and picking geometry; they follow animation without enforcing nonpenetration on the animation or root. A limb intersecting a wall may be reported by a detailed query, but does not stop the character, clamp the joint or trigger physical correction. Detailed picking uses only explicitly supplied interaction geometry (G11.1). Both representations can coexist and use the same mesh-only pipeline. **G9.5 — Revised and selected 2026-12-05:** one Collider component with independently optional physicsMesh and interactionMesh; no implicit fallback (G11.1). Existing entity layers/tags filter eligible objects within the selected domain. **G9.6:** one engine-wide BVH, independent entries for distinct geometry/pose instances, with a preferred shared entry for identical geometry and pose explicitly assigned to both roles. **G9.7 — Approved 2026-12-05:** one aggregate global BVH interaction leaf per articulated Collider, covering all bound Model3D element meshes in their committed poses. Detailed queries resolve the actual element meshes; local bounds/acceleration may be benchmarked without prescribing a local BVH. Explicit swept queries must conservatively cover their requested motion. **G9.8 — Approved 2026-12-05:** detailed interaction queries are executed on demand only, not automatically on animation ticks. Keep bounds and poses current without scanning interaction pairs. Explicit discrete and swept queries retain their respective contracts. **G9.9 — Revised 2026-12-05:** maintain an accumulated model-relative envelope of evaluated animation poses, without arbitrary padding. Grow by componentwise AABB union when new poses extend it; smaller poses do not shrink it. Cache covered animations and their conservative bounds to skip redundant bound evaluation on replay under matching geometry and pose conditions. An animation identifier alone is insufficient if coverage is incomplete or blends, procedural poses, attachments or geometry change. Cache invalidation, coverage construction and cache-sharing implementation remain open; only established conservative coverage permits skipping evaluation. Root motion still updates the world-space bound as needed. The narrow phase uses actual current element geometry; requested sweeps need trajectory coverage, not just sampled-pose bounds. Geometry lifetime/binding and attachment ownership remain open.

### G9.9.1 — Shared animation envelopes (selected 2026-12-05)

Share established animation envelopes between compatible Model3D instances where possible. Compatibility depends on collision meshes and their bindings, hierarchy and relevant animation/pose inputs, not merely a blueprint or clip name. Reuse root-relative coverage across distinct world placements, while maintaining independent instance poses, accumulated envelopes and world BVH bounds. If compatibility or coverage is uncertain, evaluate independently. Cache ownership, synchronization, invalidation and coverage construction remain open.

### G9.10 — Model3D blueprint collision mesh bindings (selected 2026-12-05)

Associate each participating element's explicit interaction collision mesh with the element in the Model3D blueprint. All compatible instances of that blueprint reuse the association and geometry with their own poses. Do not require per-instance mesh-binding overrides in the initial version. The visual mesh remains independent; a user may explicitly supply it as the collision mesh, but no implicit fallback to rendering geometry is permitted. Unbound elements retain their hierarchy role. The Collider's optional physics mesh is independent of these blueprint bindings. A Collider can opt into articulated interaction geometry through its associated Model3D instance; omitting interaction geometry disables that domain (G11.1). The exact binding/reference API, blueprint asset lifetime and mutation semantics, and attached model ownership remain open. Shared animation envelopes remain subject to G9.9.1 compatibility and invalidation requirements.

### G9.11 — Independent attached entity colliders (selected 2026-12-05)

Equipment attached as an independent entity, such as a sword attached to a hand, retains its own Collider (if supplied) and BVH entries. It follows the composed parent, model-element and attachment transforms. Its collision geometry is not included in the host Collider's aggregate interaction leaf or animation-envelope cache. Equip/unequip/rebind operations must update the attachment's pose and spatial state without changing its Collider identity. An external ray or contact query reports the actual attached entity and relevant element. The host animation cache remains valid when attachment membership changes alone, provided host geometry and pose inputs are unchanged. Blueprint elements belonging to the host Model3D remain part of its explicitly bound interaction representation; separate entities are not implicitly folded into it. Attached entities without colliders do not become collidable automatically. Host/equipment and equipment/equipment physical filtering is specified in G9.12; attachment movement is excluded from automatic physical response by G9.14.

### G9.12 — Attachment hierarchy physical filtering (approved 2026-12-05)

Automatically exclude physical collision pairs among entities in the same connected attachment hierarchy, including host/equipment pairs, indirect descendants and sibling equipment. Keep independent Collider ownership and spatial entries (G9.11). External objects remain eligible under ordinary filters. Attach/detach/reparent operations must refresh pair eligibility without stale state. This exclusion concerns physical movement and response, not explicit interaction queries; those retain their own filters and G9.3. A shared asset or unrelated scene grouping is not a sufficient reason for exclusion. G9.13 excludes host response to an attached object's external contact; G9.14 excludes attached entities from physical movement resolution.

### G9.13 — Attached objects do not block host movement (approved 2026-12-05)

If an attached sword or other equipment intersects an external wall while the host walks or animates, the host continues its allowed movement and animation. Only the host's own physics mesh participates as the moving geometry in host movement resolution. Equipment is not merged into a compound movement shape and does not transmit automatic correction constraints to its host. The equipment follows the committed attachment pose even if that creates external surface intersections; it retains its independent Collider and can be tested by explicit queries. The host still blocks/slides against eligible external obstacles according to its own physics mesh. G9.14 excludes attached entities from physical movement resolution, including as obstacles to external movers.

### G9.14 — Attached equipment excluded from physical movement (approved 2026-12-05)

Attached entities are not physical movement obstacles, including for external characters, and are not independently resolved physical movers while attached. They follow their attachment pose without blocking, pushing or penetration correction from automatic physical movement. Their Collider remains independently owned and interaction-queryable, using explicitly assigned interaction geometry only (G11.1). Unattached hosts retain normal physical movement eligibility. Detaching equipment restores ordinary physical eligibility subject to filters and initial-overlap policy; reattachment excludes it again. Keep the current spatial state and update filtering consistently across attachment changes. This does not require exposing or duplicating BVH entries; exact internal filtering is to be designed.

### G10.1 — Equipment contact reactions without physical response

Equipped weapons and other attached objects must support a trigger-like reaction when their designated contact zone meets an eligible other object. Preserve independent Collider ownership and current attachment pose (G9.11), and physical movement exclusion (G9.14). Reporting contact does not stop either participant, move the host, or modify animation automatically. Ordinary detailed interaction queries remain on demand; explicitly enabled contact monitoring uses Collider-owned Channel subscriptions (G10.1.1). It uses explicitly assigned interaction geometry (G11.1); discrete versus swept detection and event lifecycle remain undecided. The surface-only contract G1 does not by itself provide volume containment. No automatic global pair scan is required.

### G10.1.1 — Equipment contact channels (approved 2026-12-05)

Use Collider-owned `Collision::Channel` subscriptions for equipment contact reactions instead of a separate Trigger component. Only active subscriptions require autonomous monitoring on behalf of their owning Collider; an unsubscribed entity may still be a target. Preserve independent attached-entity identity and physical exclusion. The previous ContractProvider subscription API is a reference; channel types, element selection, source/target geometry, filtering, event lifecycle and continuous versus discrete detection remain to be specified. Monitoring does not change host or target movement or animation.

### G10.2 — Layer membership and directional filtering (provisional)

Entities may belong to multiple layers. For physical movement the maintainer provisionally prefers directional filtering by each Collider against target entity memberships rather than requiring mutual acceptance. This does not change automatic physical exclusion of attached equipment (G9.14), nor independently filtered contact channels. Final layer/filter API and asymmetric movement response remain under review.

### G10.3 — Spatial layers and gameplay tags

A character's Collider selects the entity layers that constrain its requested physical movement, independently of the character's own layer memberships. Gameplay tags refine explicit interaction queries and channel subscriptions rather than being required movement constraints. Attached equipment remains excluded from physical movement resolution (G9.14), including when its memberships match a mover's target layers. The empty/default policy is specified in G10.4; matching is specified in G10.5; directional response remains open.

### G10.4 — Opt-in physical layer constraints

An empty or omitted physical target-layer list selects no constraints on the character's own requested movement. Its entity layers remain available to other movers as target categories, and its Collider remains queryable for interaction and channels. Configuring a target list enables eligible physical obstacle selection without changing entity membership. Attachment exclusions continue to apply. Directional response remains to be finalized under G10.2.

### G10.5 — Multiple physical layer memberships

A character's target-layer filter accepts a candidate with at least one matching entity membership, rather than requiring every targeted layer. Multiple matching layers do not duplicate candidates. An attached object remains excluded from physical movement resolution even when it matches the filter. Empty and disjoint masks select no candidate. This is eligibility only; directional physical response remains to be finalized.

### G10.6 — Composable interaction and channel filters (historical; superseded by G10.6.3)

Equipment contact subscriptions and explicit interaction queries must support grouped AND/OR predicates over target entity layers and gameplay tags, e.g. `(Character AND Enemy) OR (Vehicle AND Hostile)` with explicitly typed layer/tag terms. Evaluate per owning entity, without duplicated candidates when several alternatives match. This does not change automatic physical movement eligibility or attachment exclusions. Exact public API, empty predicate behavior and optional negation remain open.

### G10.6.1 — Generic filter composition (historical; superseded by G10.6.3)

Equipment channel and interaction category filters are consumers of a reusable templated Boolean composition abstraction, independent of collision and ECS. Keep domain-specific category membership evaluation and conservative BVH pruning outside the generic composition contract. Exact API and representation remain open.

### G10.6.2 — External evaluation of typed expressions (historical; superseded by G10.6.3)

Use the generic typed-condition logical expression abstraction for equipment channel filters and interaction queries. Domain-specific evaluators interpret the same expression against exact category memberships and conservative aggregate summaries, without coupling generic composition to entities, meshes or the BVH. Public API and representation remain open; physical movement retains its simple layer mask.

### G10.6.3 — Predicate-based equipment and interaction filters

Equipment channel subscriptions and explicit interaction queries use a supplied bool predicate of candidate layer and tag masks, replacing mandatory typed logical expressions. The same callable contract supports arbitrary category combinations. G10.7 retains 128-bit masks unless benchmark evidence justifies a reduction; callable ownership/lifetime remains open. Evaluate on actual candidate masks; do not prune arbitrary predicates using branch union masks. Physical movement target-layer selection and attachment exclusions remain independent.

### G10.7 — Shared category mask capacity

Keep the existing independent 128-bit layer and tag masks for characters, equipment, voxel chunks and category predicates. Do not truncate high bits. A reduction to 64 bits is acceptable only if justified by practical performance evidence; no reduction is currently selected.

### G10.8 — Default interaction category eligibility

Omitting the category predicate from an explicit interaction query or active equipment contact subscription accepts all otherwise eligible target entities, including those with no layer/tag memberships. This does not remove other eligibility rules, enable monitoring without subscriptions, or change physical movement filtering or attachment exclusions.

### G10.9 — Predicate ownership for movement, raycasts and channels

A Collider owns its physical selection predicate; raycasts supply their own predicate per request. A Channel uses shared category selection for all its subscribers, not per-subscriber predicates. G10.10 selects a separate Collider-owned interaction predicate shared by all channels; attached equipment remains excluded from physical resolution independently of predicate results. Keep omitted physical selection and explicit-query defaults distinct pending any revision. Physical predicate arguments remain to be confirmed.

### G10.10 — Independent equipment interaction predicate

Collider owns separate physical and interaction predicates. All its channels use the interaction predicate; a sword can monitor enemy contacts independently of its physics predicate. Attached equipment remains excluded from automatic physical movement resolution. Raycasts and explicit interaction shape casts select targets using their own predicates rather than target-side stored predicates. Omitted physics selects no obstacles, omitted interaction selection accepts otherwise eligible targets, and monitoring requires active subscriptions. Channel geometry, event semantics and filter changes remain open.

### G10.11 — Common predicate interface and component boundary review

Physics, interaction channels and explicit queries use a common callable contract over both complete category masks. Tags may be used in a physical predicate if desired, without changing their gameplay classification role. G11.1 resolves the single-versus-separate component question in favor of one Collider with independently optional geometries. Preserve independent equipment monitoring, attachment exclusions, articulated interaction geometry, and the shared engine spatial index under any eventual layout.

### G11.1 — Optional independent meshes for characters, equipment and zones

Keep one Collider with independently optional physics and interaction geometry. A character can configure both; equipment and detection zones can configure interaction geometry alone; physics-only geometry is not a picking or channel target. A chunk intended to participate in both domains must explicitly assign both roles, possibly using the same mesh and pose to share one spatial entry. No fallback to physics or visual meshes. Preserve blueprint-bound articulated interaction geometry and attachment exclusions. A Collider with neither geometry retains its configuration but has no spatial entry. Volume occupancy and contact lifecycle remain open.

### G11.2 — Additive Collider-local layers

Keep owner Entity layers and tags, including rendering use. Effective candidate Collider layers are owner layers OR local Collider layers. Local classification does not modify the owner or sibling colliders. Owner tags remain shared gameplay information. This supports independently classified body, hitbox, equipment and sensor colliders if the proposed generic multi-Collider layout is selected; that layout remains under review.

### G11.3 — Generic Collider composition

**G11.3 — Approved 2026-12-06: generic Collider.** Each Collider represents one optional spatial geometry (a single mesh or an aggregate articulated mesh representation), owns local layers, a contact predicate and collision channels, and has no built-in physical/interaction role. Multiple Colliders of the same type may coexist on an Entity, without an artificial limit of two. Effective layers are owner layers OR local layers (G11.2); tags come from the owner. Every nonempty Collider is indexed in the common private engine BVH, with one aggregate leaf for articulated geometry. Empty geometry has no spatial entry; configuration and subscriptions may persist. Systems select geometry by predicates and explicit references rather than fixed role masks. User-defined layers such as Physical, Hitbox and Sensor are examples, not reserved names. This supersedes G9.5, G11.1 and the dual-role parts of G9.6, G10.9–G10.11: remove physicsMesh, interactionMesh and their fallback/role-selection rules. A Collider has one contact predicate shared by its channels (default accepts all otherwise eligible targets); explicit spatial queries use their own request predicates. Physical movement selection belongs to the consuming physical system/component rather than a built-in Collider role; exact Physics ownership, source Collider selection, defaults and simultaneous-response API require further review. Keep existing no-target physical default pending that review, independent contact monitoring, attachment physical exclusions, surface-only geometry, articulation/cache contracts and all CCD/tolerance decisions. Do not select or implement algorithms or a final API yet.

A character may configure a simplified whole-body Collider and a separately classified articulated Collider on the same Entity; these are ordinary instances, not special roles. An articulated Collider has one aggregate leaf and preserves actual element identity, while other Colliders retain separate bounds. Equipment remains independently owned and excluded from automatic physics while attached. A chunk can use one Collider with multiple user-defined layers to serve movement, picking and contact queries without assigning a geometry twice. No implicit use of graphics meshes. Exact selection of source Colliders by Physics and same-owner contact policies remain open.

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
| VX07 | P1 | Moving articulated character crosses chunk boundaries | Continuous root movement uses global geometry; detailed queries retain correct per-element contact and picking results |
| VX08 | P1 | Noncollidable transparent/decorative voxels | Explicit asset selection; no inferred render-material rule |
| VX09 | P1 | Voxel edit causes initial overlap | Defined recovery or explicit failure, not arbitrary ejection |
| VX10 | P2 | Entire chunk moves/rotates as a rigid body | If supported, same mesh contract; not assumed necessary for streaming |

Under G9.6 use a single engine-wide BVH. Under G9.7, index an articulated interaction representation as a single aggregate global leaf, not per part. Benchmark internal element traversal and optional local acceleration. A chunk intended for both domains explicitly assigns both roles; prefer one shared spatial entry if geometry and pose are identical (G11.1). Geometry reuse and event-driven invalidation are desired properties, not mandates for a specific data structure.
