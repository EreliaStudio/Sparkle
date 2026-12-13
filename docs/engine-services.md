# Contextual engine services (SPK-57)

`spk::services(&engine)` returns a copyable `spk::Services` value. The class encapsulates its shared data privately; no smart pointer is exposed in the public API. The engine owns the mutable data and the three spatial services directly. The shared data contains non-owning pointers to mutable service objects; `operator->` exposes a const view so clients cannot replace these pointers. Copies and assignments of a Services handle observe the same data. A default-constructed Services handle refers to the global context. On destruction the engine clears all three fields before detaching its entities and destroying its systems. Retained data handles remain valid and expose null spatial pointers. A new engine, even at the same address, has distinct data.

```cpp
spk::Services services = spk::services(&engine);
spk::Services copy = services;
auto hit = services->raycast->cast(ray);
auto report = services->shapeCast->cast(collider, displacement);
auto count = services->colliders->count();
auto& pool = spk::services()->workerPool();
```

For a retained data handle, check the field before using it when the engine might have been destroyed. Do not retain a separately extracted raw service pointer across engine destruction; nulling the shared data cannot invalidate copies of a raw pointer. Engine lifetime, data access and ECS mutation must be externally synchronized; neither the shared data nor its pointers pin the engine, and concurrent destruction and access are not supported.

The WorkerPool remains the single process-wide lazily initialized instance. All containers, including the static null-engine container and retained invalidated data, access the same pool. Its pre-initialization configuration API remains unchanged. Retrieving a container or constructing an engine does not start workers. The null-engine container has null spatial service pointers.

The engine retains the single collision BVH and its event-driven registration lifecycle. ColliderQuery exposes broad-phase traversal of effectively active colliders (the count includes inactive registered colliders); visitors must not mutate the index and return false to stop traversal. Raycast and ShapeCast preserve exact queries, filters, ordering and results. The engine no longer exposes spatial query methods.

## Lifetime and threading

Services handles do not extend the engine or spatial-service lifetime. Engine destruction clears the shared borrowed pointers. Access to these pointers and destruction must be externally serialized; a shared handle is not a synchronization mechanism. Do not retain raw service pointers across engine destruction. The shared worker pool has a separate lifetime and its own synchronization contract.
