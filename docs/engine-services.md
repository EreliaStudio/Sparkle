# Engine services

The contextual `spk::Services` value is copyable and keeps shared state internally. `spk::services(engine)` returns the engine context, while `spk::services()` returns the global context. The worker pool remains shared across contexts. Collision-specific service entries are intentionally removed in the collision refactor branch; future service interfaces must be designed and reviewed independently. See `docs/collision-refactor/00-scope.md`.
