# SPK-47 — Character movement, gravity and environmental traversal

Status: proposed design, not production implementation. Maintainer approval required for significant choices. Base: V0.1.5, afa6bd0b9fc223b6d00a8a3c04fcc77aa6b4dc00. [Linear](https://linear.app/erelia-studio/issue/SPK-47).

## Audit

The merged PhysicsSystem3D already predicts body poses, resolves relative moving-body and static mesh casts, publishes transforms parent-first, tracks penetration constraints and processes trigger events. PhysicsComponent3D owns world linear/angular velocity, is unique per entity and currently registers only nonzero-motion bodies. Collider uses explicit Physics group membership, bilateral filters, mesh geometry and OnEntry/OnExit; setIsTrigger makes any collider traversable. ChunkCollider is mesh-backed. ShapeCasting::Status distinguishes Miss, Impact, InitialContact, InitialOverlap, Unsupported and NonConvergent. PhysicsSystem3D currently consumes UpdateContext::deltaTime; verify the scheduler's fixed tick guarantee before changing it. The KnowledgeBase V2 and proposed V3 hierarchy are not the current merged API. Do not resurrect primitive collider classes or the abandoned PR #113 motor.

## D1 — Movement ownership

A. Add CharacterMovementComponent3D as an intent/config/state component consumed by PhysicsSystem3D (recommended). The physics system alone owns prediction, actual pose writes, velocities, penetration recovery and trigger processing. Character planning operates on predicted poses and the existing shared shape-cast path; no separate transform-writing character system. It may require extending motion planning to represent accepted piecewise trajectories.
B. CharacterMovementSystem3D prepares desired velocities before physics. Simpler ordinary motion, but velocity alone cannot represent certified stair or snap trajectories; ordering and stale state complicate support.
C. Independent character motor owns its transform, physics excludes that body. More isolated code, but duplicates movement policy, complicates moving pairs and trigger publication; rejected as default.
Recommendation A, pending approval. Require one active PhysicsComponent3D on each controlled entity; character component unique, no subclass of Collider, no player-specific dependencies.

## D2 — Gravity and simulation timing

A. Configurable world acceleration vector on PhysicsSystem3D and enabled/scale per PhysicsComponent3D (recommended). Existing bodies remain gravity-free by default; zero-velocity enabled bodies enter the active set. Integrate exactly once per fixed tick after input/mode transition, never on a solver iteration or trigger substep. Keep gravity and support up direction separate when acceleration is zero; validate finite values and nonnegative scales. Character opts into the same gravity, suppresses or scales it by mode, never adds it independently.
B. Per-body full gravity vector: supports local fields but increases configuration duplication; can add later if needed.
C. Separate gravity system: easier composition, but requires ordering and risks double application.
Use a caller/engine fixed simulation cadence if already guaranteed; otherwise agree a single bounded accumulator/tick owner with explicit catch-up policy. Do not silently add an independent second fixed timestep or change existing no-gravity behavior. No default physical unit convention imposed beyond existing world units; propose explicit configurable acceleration.

## D3 — Support and slope policy

A. Preserve speed measured along the supporting surface (recommended default); project desired planar direction onto walkable plane and normalize to intended speed, then solve contacts. B. Preserve horizontal speed; requires greater surface speed uphill and a safe near-vertical bound. Consider exposing both if tests justify it.
Ground is a reliable shape-cast normal satisfying dot(n, up) >= cos(maxSlopeAngle), with centralized angle/contact tolerances. Up derives from nonzero gravity or configured fallback. Cast complete collision geometry using the existing filter; never count broad-phase candidates or triggers as support. Initial overlap, unknown normal and unresolved casts are not support certificates. Retain prior support only while valid. Idle caching must invalidate on supporting collider edits/lifecycle, gravity/config/intent changes and potentially relevant nearby motion.
Snap only when not rising/jumping and previously supported or legitimately landing; bounded downward cast, no snap across unsupported ledges or invalid surfaces. Grounded inward velocity removed; steep surfaces reject uphill intent but preserve allowed lateral/downhill motion and gravity sliding. Jump is a one-shot intent, consumed at fixed tick; no double jump. Optional terminal fall speed and air-control policy. Ceiling response removes upward velocity.

## D4 — Steps and simultaneous motion

A. Trial up/forward/down at predicted poses through the existing cast infrastructure (recommended). Only if ordinary grounded forward movement is impeded; accept only if every segment is clear or has a valid permitted endpoint contact, forward progress improves, landing is walkable and elevation within the step budget measured from original support. Reject unknown casts, ceilings, unsupported and tolerance ratcheting. No intermediate real transforms or callbacks from rejected candidates. Integrate committed trajectory in shared moving-body conflict resolution; avoid chord-only trigger tests or claiming simultaneous safety from a static-only step trial.
B. Raise character using a vertical velocity when blocked: cheap, but not a certified step and can jump into ceilings or gain height.
C. Terrain-specific stairs metadata: incompatible with arbitrary mesh requirement.
Moving platforms: ordinary collisions and moving obstacles remain supported. Proposed first scope does not promise automatic riding of moving/rotating platforms; document and test boundaries. Do not retain borrowed collider pointers across ticks; stable identity plus lifetime/geometry validation if support tracking is required.

## D5 — Generic movement modes

A. A small explicit mode API: ordinary ground/air transitions plus caller-activated constrained movement (recommended). Constraint is an axis or plane with configurable speed and gravity policy. Collision checks always active. Caller uses ordinary trigger subscriptions to enable or release the constraint, determines ladder endpoints/eligibility and may request jump-away with an explicit departure intent. On release restore normal gravity and recompute support. No automatic ladder semantics or dependency on Erelia.
B. Polymorphic movement strategy extension: extensible but premature until a second substantially different mode needs hooks.
C. Hardcoded ladder mode: simple but puts gameplay semantics in Sparkle.
Start with A; later generalize only with actual use cases.

## Proposed public API (illustrative, not final)

- PhysicsSystem3D: setGravity(Vector3), gravity().
- PhysicsComponent3D: setGravityEnabled(bool), setGravityMultiplier(float), accessors.
- CharacterMovementComponent3D: configuration (ground speed, jump speed, max slope angle, max step height, ground snap distance, air control, optional max fall speed, constrained speed and gravity policy); setDesiredMovement(Vector3), requestJump(), activateConstraint(...), releaseConstraint(), isGrounded(), velocity(), groundNormal() (optional), movementMode().
- Retain current Physics group membership and bilateral layer/tag/group filters. Decide whether additional per-character obstacle filters should narrow the existing bilateral filter or reuse it directly; never bypass trigger exclusion or asymmetric physical constraints.
- World-space direction/velocity units and angle convention must be documented. Configuration validated at setters; no duplicate authoritative velocity. Character angular-motion interaction must be explicit, not silently override an existing physics body's behavior.

## Validation and delivery gates

Implement gravity, basic motion/grounding, slopes/snap, stair planning, constrained motion, test/benchmark campaigns, KnowledgeBase and CI in that order. Headless GoogleTest asserts numeric state, no unacceptable penetration, unresolved-query fail-closed behavior, deterministic replay, simultaneous characters, hierarchy/lifecycle and moving obstacles. Streamed boundaries: meshes alone cannot distinguish absent terrain from intentionally empty space; define caller-provided coverage policy or explicitly document no coverage guarantee. Trigger processing must distinguish committed paths from speculative casts. Test piecewise crossings or document existing limitation and agree scope before delivery. No new voxel-specialized algorithm.

Golden candidates use real simulation, fixed timestep/camera/duration and actual contacts: static gray, clear blue, contact green, penetration red, optional broad-phase orange, triggers wireframe. Fall/jump/ledge/ceiling, slopes/steps including rejection and seams, climbing/release, multi-character and combined scenes. Package candidates for review; do not auto-import expected references.

Benchmark 1,16,64,100,500,1000 (optional 10000) characters: grounding/idle, walking, falling, snap, slope, stairs, climbing, dense scenes. Mean/median/P95/max, per-character, casts/candidates/iterations, allocations/memory when practical; compare ordinary physics. Keep timing gates evidence-based. Linux/Windows CI, applicable sanitizers, approved GIFs, KnowledgeBase API/configuration examples including Erelia ladder, and all Linear acceptance criteria required. No merge automatically.

## Sources

- [Current PhysicsSystem3D](https://github.com/EreliaStudio/Sparkle/blob/afa6bd0b9fc223b6d00a8a3c04fcc77aa6b4dc00/src/engine/physics_system3d.cpp)
- [Physics motion](https://github.com/EreliaStudio/Sparkle/blob/afa6bd0b9fc223b6d00a8a3c04fcc77aa6b4dc00/docs/physics_motion.md)
- [Triggers](https://github.com/EreliaStudio/Sparkle/blob/afa6bd0b9fc223b6d00a8a3c04fcc77aa6b4dc00/tests/TriggerZones.md)
- [Historical KnowledgeBase record](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Sparkle/Releases/v0.1.5/Spatial%20Interaction/Implementation%20status.md)
