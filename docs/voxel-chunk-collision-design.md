# Voxel chunk geometry cache and collision system design

This note records the opt-in chunk collision design. It complements
`include/simulation/world/voxel/chunk_geometry_cache.hpp` and
`include/simulation/world/voxel/chunk_collision_system.hpp`.

## Opt-in contract

Nothing is added to a game that does not ask for mesh collision:

| Game style | What it registers | Collision cost |
| --- | --- | --- |
| Cell-query game reading `Chunk::volume().idAt(...)`, with or without rendering | nothing new, or only a `GeometryCache` for rendering | none: no `MeshCollider` or contact cooking |
| Rendering only | `Chunk::RenderingSystem` (existing 3-argument `bind`) or with a shared cache | none beyond the existing bake |
| Physics against chunk geometry | `Chunk::CollisionSystem` (+ `PhysicsSystem3D`) | one `MeshContact::prepare` per dirty chunk and one collider entry |

`GeometryCache` only produces `Voxel::Geometry`; it never creates a collider.
`RenderingSystem::bind` keeps its existing overload and optionally accepts a
shared cache so rendering does not bake the same chunks a second time.

## Ownership and ordering

- `Chunk::GeometryCache` is headless (`sparkle_world`) and owns the definition
  registry copy, occlusion cache, dirty coordinate set and baked geometry per
  loaded chunk. It subscribes to chunk edition events and collection-root
  destruction. `synchronize()` detects removals, drops stale geometry and
  rebuilds the removed chunk's loaded face neighbors.
- `Chunk::CollisionSystem` owns bookkeeping only: one `MeshCollider` binding per
  chunk entity, its group mask (default `PhysicsComponent3D::PhysicsMask`) and
  ownership flags. It consumes a `std::shared_ptr<GeometryCache>` and
  synchronizes during `_updateState`.
- Register `CollisionSystem` after systems that add or edit chunks and before
  `PhysicsSystem3D`, so chunks available at the start of an update collide in
  that same update. A chunk added later in the update becomes solid on the next
  update.
- A caller-supplied `MeshCollider` on a chunk entity is rebound and retained
  when the system unbinds; colliders created by the system are removed again.
- Both systems share the cache through `std::shared_ptr`, so neither keeps a
  dangling pointer after the other is destroyed. The collection root
  destruction releases both subscriptions.
- `GeometryCache` and `CollisionSystem` are not thread-safe, like
  `ChunkCollection`; callers serialize `synchronize()` and `find()`.

## Dependencies

Both headers live under `include/simulation/world/voxel/`; `sparkle_world`
depends on `sparkle_collision` and `sparkle_physics` for the collision type.
`Chunk::RenderingSystem` remains in `sparkle_voxel_rendering` and may include
the headless cache, never the reverse.
