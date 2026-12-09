# Traversable colliders

A trigger is an ordinary collider with setIsTrigger(true). It never blocks
motion, even when it belongs to the Physics group. No trigger component or
additional system is required. Both blocking and traversable colliders use
OnEntry and OnExit; keep the returned contracts alive. Use setContactFilter
for the existing bilateral layer, tag and group masks.

Contacts are maintained by the collider on geometry and category editions.
A closed, consistently oriented trigger mesh includes its interior. A contact
persists when a target surface is entirely inside it, and leaving the volume
emits Exit. AABB overlap alone is not a collision. The resting-contact distance
band used by blocking colliders does not expand trigger volumes.

PhysicsSystem3D also detects complete relative straight-line crossings
between actual motion endpoints. Rotation, geometry replacement and
piecewise trajectories are not exact continuous trigger queries.
Callbacks resulting from predicted physics poses are published after pose
commit, so callback changes to other bodies are not overwritten.

ColliderRenderer is an optional wireframe view of actual triangle edges.
The golden scenarios use a player who lifts a wall and a filtered-out
non-player who passes the zone but stops at the wall. New references require
visual approval. The benchmark measures 16, 64 and 256 moving bodies.

Public events are per collider pair, even when a CompositeCollider contains
multiple meshes. Distinct collider components on an entity are separate pairs.
Model element selections filter the representative hit; they are not separate
contact channels.
