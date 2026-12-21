# Light::Channel ownership and concurrency design

This note records the producer/capture design for `spk::Light::Channel`
(SPK-73 / R04). It complements the public comments in
`include/engine/light/channel.hpp` and the shadow-result contract in
`include/engine/light/result_collection.hpp`.

## Ownership

| Object | Owns | Does not own |
| --- | --- | --- |
| `Engine` | Scene registry subscriptions for light, transform and entity mutations; view list and its mutex; capture ordinals. | Selection build state or shadow result slots. |
| `EngineView` | Camera reference and view presentation settings; one `std::shared_ptr<Light::Channel>`. | Scene light sources or published selections. |
| `Light::Channel` | Selection settings, generation/admission state, single-flight build coordination, immutable published `Selection`, and `ShadowMap::ResultCollection` slots. | Light components, camera, or native GPU resources. |
| GPU render stream | Publication of shadow depth results through `Channel::publishShadowResult` for its target surface. | Selection policy or scene mutation. |

`Engine` keeps the source-edition subscriptions because they belong to its
scene lifetime and must invalidate all views owned by the engine. `Channel`
owns the selection build state machine: invalidation only advances a
generation; a later `acquire` performs the capture and publishes one immutable
selection. `EngineView` shares its channel with captured snapshots so a
snapshot remains usable after the view is removed; `Engine::removeView` closes
the channel and prevents new captures or publications while retaining already
published values.

## State groups

`Channel` has six direct members:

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
- `_shadowResultCollection`: per-surface immutable shadow result slots. Its
  dictionary/slot internals are owned by `ResultCollection`; `Channel` only
  validates admission and passes a prepared slot to the collection API.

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
4. Shadow result preparation and merge run outside the channel lock. The final
   admission check, stale-entry pruning and slot publication execute
   indivisibly while holding the channel lock; the collection dictionary lock
   is never held across GL work or channel callbacks.
5. CPU readers use `acquireLatest` only; they never create slots or publish
   results. `close()` wakes waiters and blocks new construction; retained
   snapshots keep their shared channel and already-published values.
