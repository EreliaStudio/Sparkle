# Contextual engine services (SPK-57)

`spk::services(&engine)` returns a reusable shared handle to a read-only container. ColliderQuery, Raycast and ShapeCast are distinct service objects owned by the engine. The container stores weak references to them, so retaining it does not extend engine lifetime. Lock a weak reference before use; a retained strong service reference throws on query after engine destruction. Engine lifetime and ECS mutation must be externally synchronized; locking a service does not pin the engine.

```cpp
auto services = spk::services(&engine);
if (auto raycast = services->raycast.lock()) {
    auto hit = raycast->cast(ray);
}
if (auto shapeCast = services->shapeCast.lock()) {
    auto hit = shapeCast->cast(collider, displacement);
}
if (auto colliders = services->colliders.lock()) {
    auto count = colliders->count();
}
auto& pool = spk::services()->workerPool();
```

The WorkerPool remains the single process-wide lazily initialized instance. All containers, including the null-engine container, access the same pool. Its pre-initialization configuration API remains unchanged. Retrieving a container or constructing an engine does not start workers. The null-engine container has empty spatial service references.

The engine retains the single collision BVH and its event-driven registration lifecycle. ColliderQuery exposes broad-phase traversal of effectively active colliders (the count includes inactive registered colliders); visitors must not mutate the index and return false to stop traversal. Raycast and ShapeCast preserve exact queries, filters, ordering and results. The engine no longer exposes spatial query methods. No new collision algorithm or golden reference change is intended.
