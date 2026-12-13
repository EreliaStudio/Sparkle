# Sparkle v0.1.5 architecture review

Baseline: [74a3153](https://github.com/EreliaStudio/Sparkle/tree/74a31532564978d18ab104cd668da05d8b5c1b3b). The v0.1.6 integration branch initially pointed to the same commit.

## Governing documents

The KnowledgeBase architecture principles A1–A14 are approved; the coding style is still a draft. The repository formatter remains the formatting reference. The approved workflow requires class-level design review and recorded approval before modifying architectural contracts.

## Implemented structural cleanup

Engine-owned collision, physics, queries, models, world, voxels, lights, shadows, rendering and services are grouped under `engine/` in the canonical include and source trees. Legacy headers forward to their canonical locations to avoid breaking consumers. Public C++ names, namespaces and class contracts are unchanged. Core and graphical source sets remain separate; the graphical engine sources must not enter the headless target.

The new umbrella headers use canonical paths. Other legacy include directives remain supported during migration; further cleanup can be done without changing the public API.

## Findings requiring a design decision

| Priority | Finding | Principle | Evidence and proposal |
| --- | --- | --- | --- |
| High | Physics participation has a separate manual registration path. | A7, A6 | [PhysicsComponent3D](https://github.com/EreliaStudio/Sparkle/blob/74a31532564978d18ab104cd668da05d8b5c1b3b/src/engine/physics_component3d.cpp) maintains a static engine-to-active-body map and a registered context although Component3D already participates in Registry. The active set has a real performance purpose; retain event-driven eligibility and benchmark a registry-derived working set rather than blindly removing it. |
| High | Grounding mutation crosses class boundaries. | A4, A11 | [PhysicsSystem3D](https://github.com/EreliaStudio/Sparkle/blob/74a31532564978d18ab104cd668da05d8b5c1b3b/src/engine/physics_system3d.cpp) directly updates the component's support, normal, lifetime and notification provider; the component separately clears grounding. Propose a single component-owned transition that maintains the support's dependent collection and emits notifications after a coherent update. Keep cross-object contact discovery in the system. |
| High | Physics system has many responsibilities and working sets. | A4, A7, A14 | [PhysicsSystem3D](https://github.com/EreliaStudio/Sparkle/blob/74a31532564978d18ab104cd668da05d8b5c1b3b/include/engine/physics_system3d.hpp) owns watches, contact sets, step/ground probes, motion and penetration processing. Review invariants and repeated state before considering extraction. Do not introduce separate ECS systems solely to reduce file size. |
| Medium | Services lifetime and ownership need explicit verification. | A4, A9 | [Services](https://github.com/EreliaStudio/Sparkle/blob/74a31532564978d18ab104cd668da05d8b5c1b3b/include/system/services.hpp) shares a Data object containing borrowed pointers; EngineHeadless nulls them during destruction. This correctly does not extend engine ownership, but copied handles, destruction and thread-affinity must have a documented contract. Concurrent access is not established by shared ownership alone. |
| Medium | Spatial queries depend on more than their minimal capability. | A4, A13 | [Spatial query services](https://github.com/EreliaStudio/Sparkle/blob/74a31532564978d18ab104cd668da05d8b5c1b3b/include/engine/spatial_query_services.hpp) combines several public services and result types; RaycastService and ShapeCastService borrow EngineHeadless. Review whether narrower index access suffices, and whether dependent result types should be scoped to their owner. Avoid breaking public names without approval. |
| Medium | EngineHeadless owns light registration order. | A4, A7 | [EngineHeadless](https://github.com/EreliaStudio/Sparkle/blob/74a31532564978d18ab104cd668da05d8b5c1b3b/src/engine/engine_headless.cpp) subscribes to light additions and maintains an order counter. Investigate whether the light subsystem can own this state without losing headless light ordering or introducing another authoritative registry. |

## Patterns to preserve

- Composition and intrinsic traits in Entity and PushButton (A1/A3).
- ContractProvider subscriptions and transform-driven collider invalidation (A5/A6).
- Model3D Blueprint and voxel Volume construction/publication and runtime separation (A8–A10).
- Existing Registry/Query discovery and GPU resource specialization (A7/A12).

## Validation and limitations

This is a preliminary source review and mechanical relocation, not a complete class-by-class audit. No functional or class-contract refactoring is included. Retain the current regression, golden, packaging, core-only and graphical build coverage. The complete CI suite must pass on the final revision. Local checkout/build was unavailable in the execution environment; no local build or test pass is claimed.
