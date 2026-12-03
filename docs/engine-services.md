# Contextual engine services (SPK-57, first increment)

`spk::services(&engine)` returns a reusable shared handle to a read-only container. Raycast and ShapeCast are distinct service objects owned by the engine. The container stores weak references to them, so retaining it does not extend engine lifetime. Lock a weak reference before use; a retained strong service reference throws on query after engine destruction. As with existing spatial queries, engine lifetime and ECS mutation must be externally synchronized.

```cpp
auto services = spk::services(&engine);
if (auto raycast = services->raycast.lock()) {
    auto hit = raycast->cast(ray);
}
if (auto shapeCast = services->shapeCast.lock()) {
    auto hit = shapeCast->cast(collider, displacement);
}
auto& pool = spk::services()->workerPool();
```

The WorkerPool remains the single process-wide lazily initialized instance behind `spk::Services::workerPool()`. All containers, including the null-engine container, access the same pool. Its pre-initialization configuration API remains unchanged. Retrieving a container or constructing an engine does not start workers. The null-engine container has empty spatial service references.

The engine retains ownership of the collision BVH and its lifecycle. This increment moves the query algorithms into contextual services but keeps the original engine methods as temporary delegates so the next migration can be reviewed separately. The final refactor must migrate call sites and remove those delegates. No new collision algorithm or golden reference change is intended.
