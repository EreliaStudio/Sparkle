# Contextual engine services (SPK-57)

`spk::services(&engine)` returns a borrowed pointer to the engine's read-only service container. ColliderQuery, Raycast and ShapeCast are direct members of the engine, with no separate allocation or reference counting. The container exposes non-owning const pointers. They are valid only during the engine's lifetime. Do not retain or use the container or service pointers after engine destruction; acquiring a service does not pin the engine. Engine lifetime and ECS mutation must be externally synchronized.

```cpp
auto services = spk::services(&engine);
auto hit = services->raycast->cast(ray);
auto report = services->shapeCast->cast(collider, displacement);
auto count = services->colliders->count();
auto& pool = spk::services()->workerPool();
```

The WorkerPool remains the single process-wide lazily initialized instance. All containers, including the static null-engine container, access the same pool. Its pre-initialization configuration API remains unchanged. Retrieving a container or constructing an engine does not start workers. The null-engine container has null spatial service pointers.

The engine retains the single collision BVH and its event-driven registration lifecycle. ColliderQuery exposes broad-phase traversal of effectively active colliders (the count includes inactive registered colliders); visitors must not mutate the index and return false to stop traversal. Raycast and ShapeCast preserve exact queries, filters, ordering and results. The engine no longer exposes spatial query methods.
