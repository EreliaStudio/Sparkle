# PhysicsSystem3D working sets

This note records the state review for `PhysicsSystem3D` (SPK-105 / R03).
The system remains a single `System`: collisions are discovered by the collider
services and contact tracker, while `PhysicsSystem3D` owns motion prediction,
penetration correction, grounding and trigger-event preflight. The per-tick
temporaries stay on the stack and are intentionally not persistent indexes.

## Persistent state and indexes

| Member | Purpose / mutation path | Lifetime / cleanup | Why it remains |
| --- | --- | --- | --- |
| `_watches` | Reverse lookup from collider contact id to collider pointer and weak lifetime. Added in `_syncWatch`, removed in `_unwatchContacts`; also used by contact keys, penetration and grounding checks. | While the collider is registered and included in the physics mask; cleared on `attach`. | Contact tracker callbacks supply numeric collider ids. The reverse lookup makes resolution, validation and removal constant-time instead of scanning the collider registry on every contact event. |
| `_watchIds` | Forward lookup from component pointer to collider contact id. Updated together with `_watches`; used during removal and grounding source validation. | Same lifecycle as `_watches`. | Registry removal may happen from the `Component3D` base destructor, where downcasting the removed pointer is unsafe. This map lets removal erase the right contact id and contacts without touching the destroyed object. |
| `_groupWatches` | Subscription to each collider's group-edition contract; synchronizes `_triggerColliders`, `_watches` and contacts when a collider is toggled between trigger/non-trigger or included/excluded. | One contract per registered collider; cleared on component removal and on `attach`/detach. | Group changes are event-driven; polling every collider each tick would be strictly more expensive and would delay filter changes. |
| `_triggerColliders` | Set of registered trigger components. Maintained by `_syncWatch`/`_unwatch`; checked as the fast path in `_advanceWithTriggerEvents` and while recording piecewise paths. | While registered as a trigger; cleared on detach. | The trigger snapshot preflight is expensive and unnecessary when no trigger exists. The empty-set check keeps ordinary scenes on the direct motion path. |
| `_surfaceContacts` | Normalized set of touching surface pairs that may need penetration resolution. Inserted/erased by the contact tracker (`track`) and cleaned when colliders are removed or separation is checked. | Between contact lifecycle events and solver ticks; cleared on detach. | Contacts are event-driven and can outlive a motion phase. Rebuilding the set each tick would lose contact history and would require walking every collider pair. |
| `_piecewiseMotion.colliders` | Per-tick marker for colliders whose body used a committed step/snap path. Written during prediction publication and cleared at the start of `_updateState`. | One update tick, never retained. | Trigger preflight must distinguish a genuine segment-by-segment traversed path from the straight chord between endpoints; the marker prevents a false shortcut through stepped geometry. |
| `_piecewiseMotion.paths` | Per-tick path offsets for those piecewise bodies. Written at prediction publication, consumed by `_advanceWithTriggerEvents`, cleared at the start of `_updateState`. | One update tick, never retained. | Needed to test segment crossings against stationary colliders without a persistent per-collider path history. Keeping it per tick bounds memory and avoids stale paths. |
| `_addition` / `_removal` | Registry subscriptions that attach/detach collider watches. | Tied to the system's `Simulation` attachment; resigned on detach/destruction. | Standard registration lifecycle; two contracts avoid polling the registry. |

`_statistics`, `_gravityForce` and the registry contracts are owned by the
system for its public observation/configuration surface. `_statistics` is reset
per update; `_gravityForce` is configuration.

## Per-tick temporary state

`_advanceMotion`, `_advanceWithTriggerEvents` and `_solvePenetrations` allocate
their working sets as function-local containers: moving-body snapshots and
sweeps, trigger before/after frames, contact candidates, penetration keys and
correction cycles, and traversal sort/prefix arrays. They do not outlive a
single update and are not part of the system's persistent ownership. Reusing
these as persistent members was rejected because it would retain peak memory
and stale weak lifetimes across frames; the current code clears or recreates
them each tick.

## Validation and future changes

Existing regression suites cover motion, grounding, step/snap paths, trigger
preflight, penetration cycles, watched-collider statistics and ownership
changes (`PhysicsMotionIntegrationTest`, `ColliderTriggerTest`,
`PenetrationIntegrationTest`, `CapsuleVoxelIntegrationTest`). The performance
benchmarks cover motion, trigger and penetration workloads. Any future removal
or replacement of the reverse indexes above must be backed by a benchmark
comparison on representative scenes and by lifecycle tests; no index is removed
speculatively here.
