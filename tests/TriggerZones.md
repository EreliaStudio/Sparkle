# Trigger zones

Add TriggerSystem3D to an engine, a TriggerComponent3D to a zone entity and one
or more ordinary mesh colliders marked with TriggerComponent3D::TriggerMask.
Each zone mesh must be closed and consistently wound. The same entity can have
different physical and interactive colliders. Do not mark the zone collider as
Physics unless it is intentionally also a physical obstacle.

The component's filter uses the existing independent layer, tag and group
masks. Unset dimensions are unrestricted; an explicit empty mask matches
nothing. All supplied dimensions must match a single target collider.
Trigger-marked geometry and the zone's own entity are excluded as targets.
Use a separate target collider on an entity that is also a trigger.

An entity is present if any of its eligible triangle surfaces intersects the
zone boundary or lies inside the closed zone. Boundary touch counts. A target
surface enclosing the entire zone with no surface inside is not considered
present; other collision queries remain surface-only. The winding-number
containment test assumes valid zone meshes. Multiple parts and multiple
target colliders are aggregated by entity identity.

The engine samples the initial state before entity and system updates, then
runs triggers after the other systems regardless of registration order.
Entry/Exit are transitions; Stay is sent once per tick for persistent presence.
A fully traversed zone emits Entry then Exit in the same tick for unchanged
mesh geometry under relative straight-line translation. The sweep uses the
actual endpoint displacement, not the requested velocity. It is not a full
piecewise trajectory recorder: rotations, rescaling, mesh replacement and
nonlinear intermediate trajectories have endpoint-only or approximate
coverage. Unresolved narrow-phase sweeps are exposed in system statistics.
Edits between engine ticks are treated as teleports.

Callbacks are dispatched after spatial queries and occupancy state publication.
A removed/destroyed target produces an Exit at the next update, with a null
entity pointer if destroyed; deleting a zone stops notifications. Deactivating
a zone component or its owning entity produces Exit for prior occupants on
the next active system update. Disabling the whole system clears its history.
The callback can move a wall without mutating a BVH during traversal.

TriggerZoneRenderer draws the actual triangle mesh edges in an unlit color,
without filling its surface. It follows the owning entity and animated
collider geometry. The renderer is optional and does not affect detection.

The golden scenarios use real engine motion and callbacks: an eligible player
opens a wall by lifting it, while an ineligible actor traverses the same wire
zone but stops against the wall. New GIF references must be visually approved,
not generated automatically as passing baselines.

## Shared collision frame

PhysicsSystem3D and TriggerSystem3D derive from CollisionSystem3D. A per-engine update cache is enabled when multiple collision systems are active. It shares world-space mesh snapshots keyed by collider identity and geometry revision, and exact BVH candidate queries keyed by bounds, filter and index revision. Activation is checked on each candidate use. The cache is discarded at the end of each update, including on exceptions. Blocking CCD and trigger occupancy remain separate query semantics; their narrow-phase results are not interchangeable. The sharedStatistics() API exposes collection, traversal and cross-system reuse counts. Trigger evaluation runs after normal systems, while pre-update snapshots capture the initial state.

The shared-frame benchmark exercises 16, 64 and 256 independently moving physical bodies within a filtered trigger. It reports elapsed frame time, actual mesh collections, avoided collections, actual BVH traversals, reused queries and cross-system reuse; timings are diagnostic rather than machine-dependent hard limits.
