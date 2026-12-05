# Use-case and acceptance matrix (draft)

Priority P0 = core correctness; P1 = required extended behavior to design for; P2 = investigate or explicitly defer. Priorities are proposals. Each ID must eventually have a numeric test and, where visually meaningful, a deterministic golden GIF. For a missed case, test both expected miss and an adjacent hit; don't use only scenarios that collide.

| ID | Priority | Scenario | Expected observable behavior |
|---|---|---|---|
| G01 | P0 | Generated box, sphere and capsule meshes versus identical manually supplied meshes | Identical collision/query behavior; curved primitive expectations reference actual triangles, not ideal analytic surfaces |
| D01 | P0 | Disjoint meshes, disjoint AABBs | Miss; no contact event |
| D02 | P0 | Overlapping AABBs, triangles disjoint | Miss; no false collision |
| D03 | P0 | Triangle pierces triangle, edge-edge crossing | Contact; representative contact point and normal, entity/element identity (G6) |
| D04 | P0 | Coplanar overlap; shared edge; shared vertex; separated by small gap | Each classified according to approved tolerance; winding reversal tested |
| D05 | P0 | Concave U-shaped mesh around a post; two disconnected target surfaces | Cavity clear; bridge contact only when actually reached |
| D06 | P0 | Tunnel, hollow room, arch and overhang | Interior free space stays traversable |
| D07 | P0 | Closed mesh entirely inside another, nested cavity and shell | Approved G1: miss whenever no surfaces touch or intersect; no solid containment test |
| D08 | P0 | Open wall approached from both directions, then reverse winding | G2: block front-to-back approach, allow back-to-front crossing of isolated face; reversing winding swaps behavior |
| D09 | P1 | Duplicate/reversed triangles, nonmanifold seam, self-intersecting surfaces | Follow the supported topology contract once agreed; no automatic repair or simplification (G8). Malformed or zero-area triangles are outside the geometric correctness contract. |
| D10 | P1 | Tiny gaps, grazing, nearly parallel triangles, very long skinny triangle, far origin | No false miss beyond approved error, no scale-dependent surprise |
| R01 | P0 | Ray to wall; nearest, all, any; finite length | Correct hit distance, entity/element and normal |
| R02 | P0 | Ray through opening then front-facing back wall | First eligible actual surface, not bounding box |
| R03 | P1 | Ray on edge, vertex, coplanar ray, origin on surface or zero-length start | Explicit behavior, repeatable ties |
| R05 | P0 | Ray approaches opposite sides of isolated triangle; reverse winding | Front hit, rear miss; reversing winding swaps results for nearest/any/all |
| R06 | P0 | Ray starts strictly inside outward-oriented closed convex shell | No hit on exit back-face; no containment hit under G1 |
| R04 | P1 | Camera picking articulated parts and filtered entities | Correct visible geometry identity under approved filters |
| L01 | P0 | Linear mesh cast into flat wall | First impact fraction and stop at contact |
| L02 | P0 | Fast thin object approaches oriented thin wall from blocking side between frames | No tunneling through blocking front; impact inside interval; back-side crossing tested separately (D08) |
| L03 | P0 | Clear tunnel, blocked tunnel, ceiling impact, reverse frame hit | Analytic impact fraction or miss as appropriate |
| L04 | P0 | Concave moving fork around disjoint posts | Cavity clearance; bridge hit at predicted fraction |
| L05 | P0 | Several obstacles, nearest is not first in storage | Nearest valid hit independent of traversal order |
| L06 | P0 | Initially touching, move toward/away/parallel to wall | Inward blocks; away and tangent move freely |
| L07 | P1 | Grazing edge, coplanar sweep, short/zero displacement, endpoint t=1 | Consistent geometric and blocking rules |
| A01 | P1 | Long rotating mesh hits wall or triangulated sphere proxy midway | Detect impact against actual triangles despite clear endpoints |
| A02 | P1 | Full revolution, off-center pivot, reverse rotation | Respect intended path, not endpoint-only orientation |
| A03 | P1 | Translation + rotation where neither alone hits | Detect combined-motion impact |
| A04 | P1 | Thin rapidly rotating blade, near-tangent sweep | G7: no unsafe miss; certified contact or conservative early stop within G7.1 spatial margin (default 0.001 U; rotational metric pending), otherwise unresolved |
| G07 | P0 | A mesh hits a wall with several simultaneous triangle contacts | Standard hit returns one valid representative contact point/normal and entity/element identities, with correct first impact fraction and applicable distance; no mandatory public triangle list (G6) |
| G08 | P0 | Clear endpoints with a blocking impact between them, including fast translation and angular motion | G7: no missed impact; safe stopping fraction at or before first impact, within approved spatial margin (default 0.001 U, G7.1; precise non-translational metric pending) or explicitly unresolved |
| G09 | P1 | Near-grazing query exceeding an external performance target; genuine numerical failure | Continue independently of elapsed time (G7.2); certified miss only if interval is proven clear; genuine inability to establish a valid result remains explicit, never a fabricated hit or miss |
| G10 | P0 | Same linear cast at different speeds and with different CCD margin constant values in test builds | Early-stop distance bounded by the current named constant, default 0.001 U; no missed blocking impact, no hardcoded duplicate threshold; compare correctness and latency |
| M01 | P0 | Intended movement into wall, then diagonal movement | Stop inward component, preserve allowed tangential movement |
| M02 | P0 | Floor glide, fall onto floor, wall slide, ceiling stop | Stable resting contact without sticky triangle seams; locally measurable residual penetration at resolved blocking contacts within fixed G4 tolerance (working value 0.02 U) |
| M03 | P0 | Two bodies approach head-on at high speed | Relative motion checked; no interpenetration due to independent old poses |
| M04 | P0 | Two moving bodies collide diagonally | Preserve nonblocking component for both |
| M05 | P1 | Simultaneous wall/floor corner, three-body contact chain | Stable deterministic response; no iteration-order artifact |
| M06 | P1 | Initially crossing surfaces; spawn fully inside a closed mesh without contact | Detect crossing and define recovery/failure policy; fully contained with no contact is a miss (G1); no imaginary depth |
| M07 | P1 | Immovable obstacle, impossible escape between walls | No movement of static object; explicit unresolved state |
| M08 | P1 | Slopes, steps, convex and concave corners | Define slide and character stepping separately; don't silently add stair-climb |
| M09 | P1 | Two bodies rotating, one moving and one rotating; angular/linear contact | Both trajectories considered, no endpoint-only misses |
| M10 | P0 | Persistent blocking contacts, thin wall below tolerance, small object, repeated inward movement | Residual local penetration bounded by G4 where resolvable; no accumulating drift or tunneling; geometry queries unaffected by physical tolerance |
| G02 | P0 | Same mesh under translation, rotation and positive uniform/nonuniform scale | Query actual transformed triangles; correct front orientation, normals and bounds |
| G03 | P0 | Positive nonuniform parent scale combined with child rotation | Correct composed world-space geometry and conservative bounds, including induced affine shear |
| G04 | P1 | Negative or zero scale on collision instance | Explicit unsupported-transform handling; no silent invalid result |
| G05 | P0 | Discrete positive scale change creates or removes a surface intersection | New scale applied; conservative bounds and collision state refreshed; resulting intersection detected; no scale sweep or automatic scale clamp (G5.1) |
| G06 | P1 | Discrete scale change moves a surface completely past another | No guarantee of detecting intermediate crossing; final pose queried according to G1 |
| G11 | P0 | Supply an authored mesh with valid indexed triangles and distinct coplanar subdivisions | Use the supplied geometry and winding unchanged; no implicit simplification, welding or repair. Acceleration data may be built independently (G8). |
| G12 | P0 | Animated voxel character carries one Collider with a simplified whole-body physics mesh and explicit articulated interaction geometry | Movement resolves against global mesh; detailed picking/contact queries use associated element meshes. Both follow their respective poses and supplied triangles (G9/G9.4/G9.5) |
| G13 | P0 | Provide explicit collision meshes for Model3D elements that differ from their visual geometry | Use exactly the explicitly supplied triangles at associated element poses; no automatic visual geometry fallback (G9.1); unbound elements contribute no collision geometry (G9.2) |
| G14 | P0 | Partially covered model with an unbound decorative element and a bound descendant of an unbound parent | Unbound elements contribute no ray/cast/contact geometry, but inherited transforms remain correct for bound descendants; rendering unaffected (G9.2) |
| G15 | P0 | Elements of a single articulated collider intersect at a joint or during animation; another model intersects the same elements | Ignore internal collision pairs; detect eligible external collisions and ray hits; sharing a blueprint does not exclude distinct colliders (G9.3) |
| G16 | P0 | Character's global movement mesh clears a wall while animated arm intersects it | Root movement and animation are not blocked by detailed geometry; explicit detailed contact query identifies the arm. Movement and detail representations do not physically collide with one another (G9.4) |
| G17 | P0 | Camera ray intersects a global movement proxy but misses detailed character geometry, then ray hits an animated limb | Character picking uses detailed meshes: proxy-only intersection is not a detailed hit; actual limb hit identifies the element (G9.4) |
| G18 | P0 | Global movement mesh reaches wall while animated limbs remain clear | Movement still blocks/slides according to global geometry, independently of detailed contacts (G9.4) |
| G19 | P0 | Collider without optional interaction mesh; Collider with distinct explicit interaction geometry | Physics always uses mandatory physics mesh; interaction uses explicit geometry or physics fallback exactly once; entity layers/tags filter either domain; no internal pair between representations (G9.5) |
| G20 | P0 | Identical fallback geometry and distinct independently animated interaction geometry registered in one engine BVH | Correct domain-specific candidates and bounds; fallback returned once, no duplicate hits; distinct interaction updates do not alter physics geometry/bounds (G9.6) |
| G21 | P0 | Assign, replace and remove optional interaction geometry during collider lifetime | Interaction queries switch between explicit geometry and physics fallback consistently; no stale entries, duplicate hits or lost physics registration; removal of Collider clears all its entries (G9.5/G9.6) |
| G22 | P0 | Articulated interaction geometry with many independently posed bound elements | One aggregate global interaction leaf, conservative bounds cover all participating meshes; queries return actual element identities and miss gaps inside aggregate bounds; animation updates do not alter the physics leaf's own bounds (G9.7) |
| G23 | P1 | Animated limb extends outside its previous aggregate bounds or passes through an obstacle between clear endpoints | Committed-pose queries use current aggregate bounds; explicitly swept queries conservatively cover the trajectory and retain G7 accuracy without modifying animation (G9.7) |
| G24 | P0 | Many articulated characters animate for multiple ticks without interaction queries; then issue a discrete contact query, picking ray and explicit sweep | No autonomous detailed interaction narrow-phase tests or notifications before a query; spatial state remains current; requested queries use the correct committed pose or requested trajectory (G9.8) |
| G25 | P0 | New animated pose extends beyond accumulated interaction envelope on any axis | Grow envelope by componentwise union, no arbitrary padding or shrinking on later smaller pose; refresh global leaf before queryable publication; independent physics bound unchanged (G9.9) |
| G26 | P1 | Replay previously fully covered animation with unchanged geometry and pose configuration | Reuse cached conservative envelope, avoid repeated pose-bound evaluation, preserve correct detailed hits; measure cache hits, bound updates and candidate inflation (G9.9) |
| G27 | P0 | Interrupt a new animation before its largest extension, replay it fully; blend or modify geometry; move/rotate model root | Uncovered poses must extend/re-evaluate envelope; invalidate or bypass incompatible coverage; transform model-relative envelope conservatively, without accumulating world travel; no missed query hits (G9.9) |
| G28 | P0 | Many compatible instances replay an animation already covered by one instance, at distinct world poses | Reuse shared model-relative conservative coverage without repeating per-element envelope evaluation; each instance incorporates/transforms it into its own registered bound before relying on it; preserve actual pose and element hit identity (G9.9.1) |
| G29 | P0 | Same blueprint/clip name but changed collision geometry, attachments, bind transforms or pose/path inputs; concurrent readers and animation evaluation | No incompatible or incomplete coverage reuse; evaluate uncovered poses independently; only safely published compatible coverage may be shared (G9.9.1) |
| G30 | P0 | Two instances of a Model3D blueprint with explicitly bound interaction meshes and unbound elements, at different animated poses | Reuse blueprint-defined bindings with independent poses and correct element identities; ignore unbound elements; each Collider retains its independently supplied physics mesh; no automatic graphical mesh selection or required per-instance overrides (G9.10) |
| G31 | P0 | Equip an independently collidable weapon on a character's animated hand; detach and reattach it | Weapon retains independent Collider identity, geometry and spatial entries at its composed attachment pose; host interaction envelope excludes weapon; external queries identify actual weapon; no stale bounds; no host cache invalidation solely for membership changes (G9.11) |
| G32 | P1 | Attach an entity with no Collider or attach an independent nested Model3D | No implicit collision geometry for the noncollidable entity; an independently collidable nested model retains its own entries and element identities; host/equipment pair response follows the separate pending filtering contract (G9.11) |
| G33 | P0 | A host with multiple directly and indirectly attached collidable entities, including sibling equipment | No physical contacts or constraints between members of the same attachment hierarchy; external pairs remain eligible under ordinary filters; explicit interaction queries are not suppressed solely by this physical exclusion (G9.12) |
| G34 | P0 | Attach, detach or reattach equipment between independent hosts; independent entities share a blueprint or layer/tag | Pair eligibility follows committed attachment hierarchy without stale exclusions or cached contacts; unrelated entities remain eligible under ordinary filters (G9.12) |
| E01 | P0 | Add/remove/disable/re-enable collider; change mesh and transform | Queries reflect committed state; no stale bounds/contact |
| E02 | P0 | Entity parents move; hierarchy detach; two engine contexts | Correct global transforms, isolated worlds and safe lifetime |
| E03 | P1 | Layer/tag filter change during persistent contact; callback moves entity | Predictable ordering/reentrancy, no stale references |
| E04 | P1 | Same mesh shared by 1,000 objects; different poses | Correct independent instances, shared geometry data |
| E05 | P1 | Concurrent queries and scene publication | Defined synchronization/snapshot semantics; no data races |
| X01 | P2 | Trigger through opening or region | Enter/stay/exit behavior defined independently of solid response |
| X02 | P2 | Deformed/skinned mesh or topology change during step | Explicitly supported with update contract, or documented exclusion |

## Motion contract discussion

The old physics system used a two-phase update. A future design must at minimum detect collisions across the same intended time interval for all moving bodies; committing each body sequentially must not hide a collision. Whether to retain a two-phase implementation is open. User-controlled transforms, animated transforms, teleports and physics-intended movement have different meanings. Under G9.4, detailed animated contacts do not feed movement constraints or alter the animation; only movement-purpose geometry participates in physical response. A teleport should not silently be treated as a swept physical move unless explicitly requested. Initial-overlap recovery for surfaces is not a generally unique minimum translation vector; allow clear failure when a correction cannot be inferred. Determine priorities for static/kinematic/dynamic participants, simultaneous response and permissible residual overlap before implementing a solver.
