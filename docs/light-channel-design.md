# Light::Channel ownership and concurrency design

This note records the producer/capture design for `spk::Light::Channel`
(SPK-73 / R04). It complements the public comments in
`include/engine/light/channel.hpp` and the shadow-result contract in
`include/engine/shadow_map/result_collection.hpp`.

## Ownership

| Object | Owns | Does not own |
| --- | --- | --- |
| `Engine` | Scene registry subscriptions for light, transform and entity mutations; view list and its mutex; capture ordinals. | Selection build state or shadow result slots. |
| `EngineView` | Camera reference and view presentation settings; one `std::shared_ptr<Light::Channel>` and one `std::shared_ptr<ShadowMap::ResultCollection>` shared with captured snapshots. | Scene light sources, published selections or native GPU resources. |
| `Light::Channel` | Selection settings, generation/admission state, single-flight build coordination, immutable published `Selection`, and guarded shadow-admission validation. | Shadow result slots, light components, camera, or native GPU resources. |
| `ShadowMap::ResultCollection` | Per-surface immutable shadow result slots and their lifetime. | Selection policy, admission state, or native GL objects. |
| GPU render stream | Publication of shadow depth results through `ResultCollection::publishShadowResult` for its target surface, using the channel's admission guard. | Selection policy or scene mutation. |

`Engine` keeps the source-edition subscriptions because they belong to its
scene lifetime and must invalidate all views owned by the engine. `Channel`
owns the selection build state machine: invalidation only advances a
generation; a later `acquire` performs the capture and publishes one immutable
selection. `EngineView` shares its channel and result collection with captured
snapshots so a snapshot remains usable after the view is removed;
`Engine::removeView` closes the channel and prevents new captures or
publications while already-published values stay reachable through the
retained collection.

`Light::Channel` does not depend on `ShadowMap::Result` or
`ShadowMap::ResultCollection`. `ResultCollection` accepts the admission
validation explicitly from a caller-supplied source (normally the channel)
and only stores data that includes `Light::Selection::Entry` as an input
snapshot.

## State groups

`Channel` has four direct member groups:

- `_host`: the `Engine`-provided view mutex and light-candidate capture hook.
- `_mutex` / `_ready`: protects the state groups and wakes concurrent readers
  waiting for a single in-flight build.
- `_settings` (`SelectionSettings`): user-configurable selection and shadow
  budgets (`limit`, `hysteresis`, target/maximum shadow counts, priority
  tolerance, selection hysteresis). Setters validate before acquiring the
  lock, update only changed values, and invalidate the generation.
- `_state` (`BuildState`): mutable build/published state (`generation`,
  `lastAdmission`, immutable `published` selection, `resetNext`, `building`,
  `closed`). These fields are read and updated together while publishing a
  selection or closing the channel.

## Concurrency contract

1. Lock order is `Engine::_viewMutex` before `Channel::_mutex` when both are
   needed. Candidate snapshots are captured under the host view mutex without
   holding the channel mutex. Publication acquires the host view mutex and then
   the channel mutex so invalidation from `Engine` cannot race publication.
2. `Channel::acquire` is single-flight. Concurrent readers share one published
   immutable `Selection`; a failed build clears `building` without consuming
   history or admissions. Invalidation during a build makes the stale result
   retry with a fresh generation.
3. Admission identities are allocated only on publication. Reusing a previous
   admission is allowed only for the same registration/type and a compatible
   point-shadow selection state. Revocation changes either the generation or
   the published admission, which makes queued GPU publications fail closed.
4. Shadow result preparation and merge run outside the channel admission lock.
   The final admission check, stale-entry pruning and slot publication execute
   indivisibly while holding `Channel::ShadowAdmissionGuard`; the collection
   dictionary lock is never held across GL work or channel callbacks.
5. CPU readers use `acquireLatest` only; they never create slots or publish
   results. `close()` wakes waiters and blocks new construction; retained
   snapshots keep their shared channel and result collection values, while
   publication and resolution fail closed once the channel is closed.
