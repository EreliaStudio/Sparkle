# Sparkle v0.1.5 architecture review

Baseline: [74a3153](https://github.com/EreliaStudio/Sparkle/tree/74a31532564978d18ab104cd668da05d8b5c1b3b). The v0.1.6 integration branch initially pointed to the same commit.

## Governing documents

The KnowledgeBase architecture principles A1–A18 are approved; the coding style is still a draft. The repository formatter remains the formatting reference. The approved workflow requires class-level design review and recorded approval before modifying architectural contracts.

## Implemented structural cleanup

Engine-owned collision, physics, queries, models, world, voxels, lights, shadows, rendering and services are grouped under `engine/` in the canonical include and source trees. Legacy include paths have been removed; consumers using individual headers must migrate to the canonical paths. At the structural migration checkpoint, public C++ names, namespaces and class contracts were unchanged. Core and graphical source sets remain separate; the graphical engine sources must not enter the headless target.

All tracked C++ include directives have been migrated to canonical paths. No forwarding headers are retained.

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

This initial checkpoint was a preliminary source review and mechanical relocation, not a complete class-by-class audit. The later Channel state reduction is tracked separately in SPK-73. Retain the current regression, golden, packaging, core-only and graphical build coverage. The complete CI suite must pass on the final revision. Local checkout/build was unavailable in the execution environment; no local build or test pass is claimed.


## Class complexity review — 2026-12-13

Reviewed source revision: [f22576c](https://github.com/EreliaStudio/Sparkle/tree/f22576c82edb35c532eaa84c55814dafd2d9db6c). Governing architecture: [A1–A18, including the approved class complexity checklist](https://github.com/EreliaStudio/KnowledgeBase/blob/7bc7bdfbd61fb035fcc621fd9ea6c6ded681c50d/ARCHITECTURE_STYLE.md). AGENTS.md is synchronized. Coding style remains draft; the project formatter remains the formatting reference.

This continuation is a **partial declaration-level screening plus targeted source review**, not a completed class-by-class audit. Header counts are not class counts (headers may contain several types, nested types or no class). A screened declaration without a finding is not validated; implementation, call sites, lifetime, exceptions, concurrency and tests still require review as applicable. No C++ contract or implementation changes are made in this documentation commit.

### Findings and follow-up

| ID | Priority | Status | Class | Rules | Evidence and proposal |
| --- | --- | --- | --- | --- | --- |
| R01 | High | Confirmed duplication | MeshCollider / ChunkCollider | A12, A18 | [MeshCollider implementation](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/collision/mesh_collider.cpp) and [ChunkCollider implementation](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/collision/chunk_collider.cpp) are identical except for class and diagnostic names. Prefer MeshCollider for chunk geometry; verify all type-based consumers and external API requirements before removing the type. If distinct identity is essential, specialize identity only, not the mesh mechanism. |
| R02 | High | Confirmed encapsulation issue | PhysicsComponent3D / Grounded | A4, A7, A11, A15 | [component](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/physics/physics_component3d.cpp#L83-L108) maintains a manual active-body index in addition to the registry; this is a working set with a performance purpose, not automatically redundant. [grounding transition](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/physics/physics_system3d.cpp#L690-L718) mutates support, lifetime, reverse links and notification provider directly. Centralize support transitions in the component; benchmark alternatives to the active index. |
| R03 | High | Candidate — profile first | PhysicsSystem3D | A4, A15, A18 | [declaration](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/physics/physics_system3d.hpp) owns _watches, _watchIds, _groupWatches, trigger and contact sets and two piecewise-motion stores. Review each index and temporary working set; do not remove reverse indexes or event-driven state without measuring. Keep one physics system. |
| R04 | High | Confirmed dependency issue | Engine / Light::Channel | A4, A16, A17 | [Engine](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/rendering/engine.hpp) owns three families of light/transform/entity subscriptions and Channel accesses its view mutex. [Channel](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/light/channel.cpp#L285-L445) still coordinates concurrent construction. Complete SPK-73 producer/capture design; preserve invalidation and generation consistency. The six-member target has not been implemented. |
| R05 | High | Confirmed encapsulation issue | ShadowMap::ResultCollection | A4, A11 | [ResultCollection](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/shadow_map/result_collection.hpp) exposes its private slots and entries to Channel through friendship. Move collection-owned merge/storage behavior to the collection while preserving atomic admission validation and surface lifetime. |
| R06 | High | Confirmed unsafe exception path (static) | RadioButtonGroup / RadioButton | A5, A11, A17 | [_applySelection](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/ui/widget/radio_button.cpp#L223-L260) manually sets _synchronizing before invoking indicator changes that can throw through the [state callback](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/ui/widget/radio_button.cpp#L21-L27). An exception can leave the flag true and the selection partly updated. Restore guard state on every exit and ensure group invariants before notifying external observers. Add throwing-observer and subsequent-selection tests. Not reproduced by running a test. |
| R07 | High | Confirmed unsafe exception path (static) | NumericSpinBox | A5, A11, A17 | [_synchronizeText](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/ui/widget/numeric_spin_box.hpp#L130-L149) sets _synchronizing before TextEdit::setText and clears it only on success. A throwing edition callback can leave text-to-value synchronization disabled. Establish exception-safe coordination and test subsequent valid user edits. |
| R08 | Medium | Confirmed excessive dependency | RaycastService | A16 | [implementation](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/collision/raycast_service.cpp#L12) uses EngineHeadless to access its collision BVH. Prefer the narrow index capability, with identical front-face, distance and filtering semantics. |
| R09 | Medium | Confirmed duplication / candidate | ShapeCastService | A12, A13, A16 | [linear](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/collision/shape_cast_service.cpp#L10-L30) and [angular](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/collision/angular_shape_cast_service.cpp#L8-L28) duplicate hit ordering. Share the ordering and reporting contract; depend on the collider query capability plus the minimal engine identity required for context validation. Review result-type scoping; do not merge algorithms with different CCD guarantees. |
| R10 | Medium | Candidate — lifetime contract | Services / EngineHeadless | A4, A9, A17 | [services](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/services.hpp) has shared mutable backing containing borrowed pointers, nulled by [engine destruction](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/engine_headless.cpp#L30-L41). Concurrent destruction safety is not established by shared ownership. Keep value-like handles; clarify thread affinity and lifetime instead of adding locks speculatively. |
| R11 | Medium | Candidate — measured cache | CompositeCollider | A15 | [bounds computation](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/collision/composite_collider.cpp#L172-L221) caches world transform and bounds in each Part and repeats them in _worldParts. Review whether one cached representation can satisfy both queries and bounds aggregation. Measure before removing cached geometry. |
| R12 | Medium | Candidate — derived state | EngineView / CaptureContext | A8, A15 | [capture](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/rendering/engine_view.cpp#L215-L229) keeps a captured Camera3D and four derived matrices. Some values may be justified by many render consumers; check immutable camera access costs and eliminate only proven redundant data. Layer names/masks have distinct user/API and filtering purposes. |
| R13 | Medium | Candidate — real state size | ShadowMap::RenderingSystem / DepthCommand | A4, A15, A18 | [private State and command](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/shadow_map/rendering_system.cpp#L640-L714) contains a LightCache holding cascades, point faces and ordinary depth-map resources together. A one-member public class does not establish simplicity. Consider type-specific mutually exclusive cache data only if it reduces actual allocation and invariant burden; preserve resource reuse and render-thread ownership. |
| R14 | Medium | Candidate — representation | ModelView | A15, A18 | [item binding and selection](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/ui/model_view.hpp#L169-L204) maintains parallel _items and _boundRows vectors and swaps them in lockstep. Represent each reusable item with its bound-row metadata. This is a genuine invariant simplification, not a member-count target. Stable RowID and current row index serve different purposes; profile row lookup before removing either. |
| R15 | Medium | Candidate — notification semantics | TextEdit | A2, A11, A15 | [selection update](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/ui/widget/text_edit.cpp#L240-L269) derives _selectionState from cursor and anchor, but also uses it to detect notification changes. Investigate deriving the range on demand with centralized edits that compare before/after. Preserve drag direction, visible window, validation, clipboard and exception behavior. |
| R16 | Medium | Confirmed derivable data / candidate | SpriteSheet | A15 | [sprite construction](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/graphics/sprite_sheet.cpp#L27-L47) stores grid count, reciprocal unit and every regular UV section. A section is computable from grid dimensions and index. Consider returning a section by value; preserve bounds checking, empty-sheet behavior, and assess bulk iteration/reference API and performance before changing them. |
| R17 | Medium | Candidate — common mechanism | CheckBox / RadioButton | A1/A3, A12, A18 | [CheckBox](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/ui/widget/check_box.cpp) and [RadioButton](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/ui/widget/radio_button.cpp) compose the same indicator, label and layout and share press handling. Identify real common behavior; preserve group-exclusive selection and do not invent a base solely for member count. |
| R18 | Medium | Candidate — common mechanism | NumericSpinBox / SpinBox | A12, A18 | [NumericSpinBox](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/ui/widget/numeric_spin_box.hpp) and [SpinBox](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/ui/widget/spin_box.hpp) duplicate numeric-control geometry and button/text composition (SpinBox saturates arithmetic, while NumericSpinBox does not). Compare editable-text versus bounded button-controlled contracts before consolidating; do not conflate distinct functionality. |
| R19 | Medium | Candidate — cohesive record | Window::State | A4, A18 | [focus implementation](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/core/window_state.cpp#L62-L96) stores focused widgets and two lifecycle contract arrays in parallel. One focus record per channel expresses their shared lifecycle and prevents indexing mismatches. This reduces invariant complexity, not underlying data. Keep separate Native/State/Surface thread ownership. |
| R20 | Medium | Candidate — distinct per-coordinate states | WorldStreamingSystem::ChunkRequestManager | A11, A15, A18 | [request manager](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/world/world_streaming_system.hpp#L198-L414) holds _pending, _retryAt, _absent and retired answers. Examine mutually exclusive per-coordinate request states and centralized transitions; retain retired in-flight answers and generation identity where necessary. Preserve retry, cancellation, priority and request budget semantics. |
| R21 | Low | Candidate — configuration vs instance | Model3D::Animator | A10, A15 | [declaration](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/model3d/animator.hpp) has an explicit borrowed model lifetime contract and per-instance animation map plus default clip and running state. If many animators share identical configuration, consider an immutable reusable definition; keep unique running state. Do not introduce shared storage without demonstrated reuse. |
| R22 | Low | Candidate — state ownership | Entity / RenderingSystem | A11, A15 | [Entity](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/entity.cpp#L42-L122) stores names and masks and maintains both. Names are observable and mask filtering is hot; retain the derived mask unless profiling supports removal. Review common coherent category mutation across [RenderingSystem](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/include/engine/rendering/rendering_system.hpp). |
| R23 | Low | Candidate — state distinction | PushButton | A2, A15 | [icon state](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/ui/widget/push_button.cpp#L335-L414) keeps _hasIcon independently of two exposed icon constituents. removeIcon hides without clearing the resources, so _hasIcon is not simply redundant under the current contract. Decide whether hiding and removing are distinct operations before reducing state. Preserve composition and public visual customization. |
| R24 | Low | Candidate — shared representation | Lighting::System | A8, A9, A15 | [captured lighting payload](https://github.com/EreliaStudio/Sparkle/blob/f22576c82edb35c532eaa84c55814dafd2d9db6c/src/engine/lighting/system.cpp#L18-L105) copies Selection and retains converted GPU data. GPU layout and historical shading are distinct requirements. Consider sharing the existing immutable Selection instead of copying it when lifetime and performance justify it; keep converted data if reused. |

### Patterns provisionally retained

- Component / Component2D / Component3D, Behaviour / Behaviour2D / Behaviour3D and System: small role-specific contracts, meaningful trait and registry specialization (A1/A3, A7). Entity2D/3D transform references represent mandatory constituents; review attachment ownership before changing them.
- MeshCollider: a single mesh and shape-specific overrides are appropriate; Model3DCollider has binding plus edition/destruction contracts with distinct purposes (A4/A5/A12). The base Collider's contact state, reverse support links, and broad friendship still require a detailed joint review with physics.
- Transform2D / Transform3D, CameraComponent3D and Light::Spot: derived caches are intentional candidates for measurement, not grounds for blanket removal. CachedData does not itself establish thread safety (A6/A8/A15).
- Volume, Shape, Definition, Prefab, Blueprint, Animation, Material, Palette and Geometry::MeshBVH: immutable shared definitions and builders are useful patterns (A8–A10). Review builders' consumed states and all mutable internals separately.
- GPUResource, BufferGPUResource, Texture, Framebuffer, Sampler, VertexBuffer and VertexArray: resource lifetime and specialization have a coherent design direction (A9/A12). MeshBuffer directly composes buffers and vertex array. No removal merely to reduce counts.
- ThreadSafeSlot and ProtectedData: explicit publication and lock-bound access contracts are meaningful (A8/A17). Pool, CapacityPool, ContractProvider and WorkerPool hide legitimately shared lifetime state, but their nested state and synchronization still require deep review (A18).
- WorldStreamingSystem's InterestPlan and ChunkRequestManager have distinct functional roles; LocalChunkRequester genuinely uses a generator and worker pool, not just one-time data. Do not remove required dependencies (A16).
- IScrollArea / ScrollArea, CheckableIconButton, ScrollBar and InterfaceWindow: meaningful composition; preserve subscriptions and public access to constituents (A1–A5). Their layout state and exception guarantees remain to be verified.

### Coverage tracker

362 public/internal include-tree headers inventoried; 143 declaration screens completed in this continuation, 219 not yet screened in this continuation. There are 248 source-tree .cpp files; this pass did not review all of them. Prior Channel review is recorded in SPK-73 and is not included in the header screen count below.

| Include area | Headers | Screened | Pending |
| --- | ---: | ---: | ---: |
| asset | 2 | 0 | 2 |
| concept.hpp | 1 | 0 | 1 |
| container | 25 | 10 | 15 |
| core | 19 | 2 | 17 |
| design_pattern | 16 | 4 | 12 |
| diagnostics | 2 | 0 | 2 |
| engine | 169 | 80 | 89 |
| exception.hpp | 1 | 0 | 1 |
| file_utils.hpp | 1 | 0 | 1 |
| geometry | 15 | 3 | 12 |
| graphics | 25 | 16 | 9 |
| input | 4 | 0 | 4 |
| math | 10 | 1 | 9 |
| network | 14 | 5 | 9 |
| primitive3d | 1 | 0 | 1 |
| sparkle.hpp | 1 | 0 | 1 |
| sparkle_core.hpp | 1 | 0 | 1 |
| sparkle_graphics.hpp | 1 | 0 | 1 |
| system | 3 | 0 | 3 |
| threading | 3 | 1 | 2 |
| type | 5 | 0 | 5 |
| ui | 43 | 21 | 22 |

<details>
<summary>Screened header paths (declaration-level only)</summary>

- `include/container/byte_stream.hpp`
- `include/container/cached_data.hpp`
- `include/container/capacity_pool.hpp`
- `include/container/data_model.hpp`
- `include/container/double_buffer.hpp`
- `include/container/named_mask.hpp`
- `include/container/pool.hpp`
- `include/container/protected_data.hpp`
- `include/container/thread_safe_collection.hpp`
- `include/container/thread_safe_slot.hpp`
- `include/core/application.hpp`
- `include/core/window.hpp`
- `include/design_pattern/contract_provider.hpp`
- `include/design_pattern/life_cycle.hpp`
- `include/design_pattern/trait/activable_trait.hpp`
- `include/design_pattern/trait/inherence_trait.hpp`
- `include/engine/behaviour.hpp`
- `include/engine/behaviour2d.hpp`
- `include/engine/behaviour3d.hpp`
- `include/engine/behaviour_collection.hpp`
- `include/engine/client_entity_hierarchy.hpp`
- `include/engine/collision/chunk_collider.hpp`
- `include/engine/collision/collider.hpp`
- `include/engine/collision/composite_collider.hpp`
- `include/engine/collision/mesh_collider.hpp`
- `include/engine/collision/model_3d_collider.hpp`
- `include/engine/collision/spatial_query_services.hpp`
- `include/engine/component.hpp`
- `include/engine/component2d.hpp`
- `include/engine/component3d.hpp`
- `include/engine/component_collection.hpp`
- `include/engine/contextualizable_trait.hpp`
- `include/engine/engine_headless.hpp`
- `include/engine/entity.hpp`
- `include/engine/entity2d.hpp`
- `include/engine/entity3d.hpp`
- `include/engine/entity_attachment.hpp`
- `include/engine/entity_attachment_collection.hpp`
- `include/engine/entity_hierarchy.hpp`
- `include/engine/light/contributor.hpp`
- `include/engine/light/directional.hpp`
- `include/engine/light/point.hpp`
- `include/engine/light/spot.hpp`
- `include/engine/lighting/system.hpp`
- `include/engine/model3d/animation.hpp`
- `include/engine/model3d/animator.hpp`
- `include/engine/model3d/blueprint.hpp`
- `include/engine/model3d/object.hpp`
- `include/engine/model3d/object_headless.hpp`
- `include/engine/physics/physics_component3d.hpp`
- `include/engine/physics/physics_system3d.hpp`
- `include/engine/publishable_entity.hpp`
- `include/engine/query/from_registry.hpp`
- `include/engine/query/query.hpp`
- `include/engine/reference_frame.hpp`
- `include/engine/registry.hpp`
- `include/engine/rendering/ambient_light.hpp`
- `include/engine/rendering/camera_component3d.hpp`
- `include/engine/rendering/engine.hpp`
- `include/engine/rendering/engine_view.hpp`
- `include/engine/rendering/render_pass.hpp`
- `include/engine/rendering/render_snapshot.hpp`
- `include/engine/rendering/rendering_object_trait.hpp`
- `include/engine/rendering/rendering_system.hpp`
- `include/engine/server_entity_hierarchy.hpp`
- `include/engine/services.hpp`
- `include/engine/shadow_map/point_budget.hpp`
- `include/engine/shadow_map/rendering_system.hpp`
- `include/engine/shadow_map/result_collection.hpp`
- `include/engine/system.hpp`
- `include/engine/system_collection.hpp`
- `include/engine/transform2d.hpp`
- `include/engine/transform3d.hpp`
- `include/engine/voxel/definition.hpp`
- `include/engine/voxel/mesher.hpp`
- `include/engine/voxel/palette.hpp`
- `include/engine/voxel/prefab.hpp`
- `include/engine/voxel/renderer.hpp`
- `include/engine/voxel/rendering_system.hpp`
- `include/engine/voxel/shape.hpp`
- `include/engine/voxel/volume.hpp`
- `include/engine/world/chunk.hpp`
- `include/engine/world/chunk_collection.hpp`
- `include/engine/world/chunk_interest.hpp`
- `include/engine/world/chunk_requester.hpp`
- `include/engine/world/generator.hpp`
- `include/engine/world/height_map.hpp`
- `include/engine/world/local_chunk_requester.hpp`
- `include/engine/world/surface_grid.hpp`
- `include/engine/world/voxel/biome_generator.hpp`
- `include/engine/world/voxel/chunk.hpp`
- `include/engine/world/voxel/chunk_mesher.hpp`
- `include/engine/world/voxel/chunk_rendering_system.hpp`
- `include/engine/world/voxel/prefab_distribution.hpp`
- `include/engine/world/world_observer.hpp`
- `include/engine/world/world_streaming_system.hpp`
- `include/geometry/bvh.hpp`
- `include/geometry/geometric_mesh.hpp`
- `include/geometry/mesh_bvh.hpp`
- `include/graphics/font.hpp`
- `include/graphics/image.hpp`
- `include/graphics/material.hpp`
- `include/graphics/opengl/buffer_gpu_resource.hpp`
- `include/graphics/opengl/cube_map.hpp`
- `include/graphics/opengl/framebuffer.hpp`
- `include/graphics/opengl/gpu_resource.hpp`
- `include/graphics/opengl/gpu_resource_collection.hpp`
- `include/graphics/opengl/mesh_buffer.hpp`
- `include/graphics/opengl/program.hpp`
- `include/graphics/opengl/sampler.hpp`
- `include/graphics/opengl/texture.hpp`
- `include/graphics/opengl/vertex_array.hpp`
- `include/graphics/opengl/vertex_buffer.hpp`
- `include/graphics/palette.hpp`
- `include/graphics/sprite_sheet.hpp`
- `include/math/camera_3d.hpp`
- `include/network/client.hpp`
- `include/network/connection.hpp`
- `include/network/message_dispatcher.hpp`
- `include/network/remote_node.hpp`
- `include/network/server.hpp`
- `include/threading/worker_pool.hpp`
- `include/ui/model_view.hpp`
- `include/ui/widget.hpp`
- `include/ui/widget/check_box.hpp`
- `include/ui/widget/checkable_icon_button.hpp`
- `include/ui/widget/combo_box.hpp`
- `include/ui/widget/icon_button.hpp`
- `include/ui/widget/image_label.hpp`
- `include/ui/widget/interface_window.hpp`
- `include/ui/widget/menu_bar.hpp`
- `include/ui/widget/numeric_spin_box.hpp`
- `include/ui/widget/push_button.hpp`
- `include/ui/widget/radio_button.hpp`
- `include/ui/widget/scroll_area.hpp`
- `include/ui/widget/scroll_bar.hpp`
- `include/ui/widget/slider_bar.hpp`
- `include/ui/widget/spin_box.hpp`
- `include/ui/widget/tab_widget.hpp`
- `include/ui/widget/text_area.hpp`
- `include/ui/widget/text_edit.hpp`
- `include/ui/widget/text_label.hpp`
- `include/ui/widget/workspace.hpp`

</details>

<details>
<summary>Pending header paths</summary>

- [ ] `include/asset/factory.hpp`
- [ ] `include/asset/manager.hpp`
- [ ] `include/concept.hpp`
- [ ] `include/container/byte_view.hpp`
- [ ] `include/container/flags.hpp`
- [ ] `include/container/grid_2d.hpp`
- [ ] `include/container/histogram.hpp`
- [ ] `include/container/json/catalog.hpp`
- [ ] `include/container/json/concepts.hpp`
- [ ] `include/container/json/error.hpp`
- [ ] `include/container/json/object.hpp`
- [ ] `include/container/json/reader.hpp`
- [ ] `include/container/polymorphic_container.hpp`
- [ ] `include/container/priority_queue.hpp`
- [ ] `include/container/rolling_statistic.hpp`
- [ ] `include/container/thread_safe_fifo.hpp`
- [ ] `include/container/thread_safe_queue.hpp`
- [ ] `include/container/thread_safe_set.hpp`
- [ ] `include/core/context/render_context.hpp`
- [ ] `include/core/context/update_context.hpp`
- [ ] `include/core/event/event.hpp`
- [ ] `include/core/event/event_dispatcher.hpp`
- [ ] `include/core/event/platform_request.hpp`
- [ ] `include/core/event/record.hpp`
- [ ] `include/core/event/render_request.hpp`
- [ ] `include/core/event/update_request.hpp`
- [ ] `include/core/platform/chronometer.hpp`
- [ ] `include/core/platform/clipboard.hpp`
- [ ] `include/core/platform/controlled_timer.hpp`
- [ ] `include/core/platform/message_queue.hpp`
- [ ] `include/core/platform/system_timer.hpp`
- [ ] `include/core/platform/timer.hpp`
- [ ] `include/core/platform/wake_event.hpp`
- [ ] `include/core/platform/window.hpp`
- [ ] `include/core/window_surface_render_target.hpp`
- [ ] `include/design_pattern/publishable.hpp`
- [ ] `include/design_pattern/singleton.hpp`
- [ ] `include/design_pattern/trait/geometry_state_trait.hpp`
- [ ] `include/design_pattern/trait/memento_trait.hpp`
- [ ] `include/design_pattern/trait/name_trait.hpp`
- [ ] `include/design_pattern/trait/query_source_trait.hpp`
- [ ] `include/design_pattern/trait/render_snapshot_contributor_trait.hpp`
- [ ] `include/design_pattern/trait/resizeable_trait.hpp`
- [ ] `include/design_pattern/trait/statefull_trait.hpp`
- [ ] `include/design_pattern/trait/updatable_by_device_trait.hpp`
- [ ] `include/design_pattern/trait/updatable_trait.hpp`
- [ ] `include/design_pattern/trait/versioned_trait.hpp`
- [ ] `include/diagnostics/logger.hpp`
- [ ] `include/diagnostics/profiler.hpp`
- [ ] `include/engine/collision/constants.hpp`
- [ ] `include/engine/collision/hit.hpp`
- [ ] `include/engine/collision/penetration_solver.hpp`
- [ ] `include/engine/collision/shape_cast.hpp`
- [ ] `include/engine/constants.hpp`
- [ ] `include/engine/light/channel.hpp`
- [ ] `include/engine/light/constants.hpp`
- [ ] `include/engine/light/frustum.hpp`
- [ ] `include/engine/light/prioritizer.hpp`
- [ ] `include/engine/light/selection.hpp`
- [ ] `include/engine/light/shadow_filter.hpp`
- [ ] `include/engine/physics/physics_constants.hpp`
- [ ] `include/engine/publishable_attachment.hpp`
- [ ] `include/engine/publishable_behaviour.hpp`
- [ ] `include/engine/publishable_component.hpp`
- [ ] `include/engine/publishable_entity2d.hpp`
- [ ] `include/engine/publishable_entity3d.hpp`
- [ ] `include/engine/query/contain_behaviour.hpp`
- [ ] `include/engine/query/contain_component.hpp`
- [ ] `include/engine/query/exclude.hpp`
- [ ] `include/engine/query/from.hpp`
- [ ] `include/engine/query/intersect.hpp`
- [ ] `include/engine/query/operations.hpp`
- [ ] `include/engine/query/query_operations.hpp`
- [ ] `include/engine/query/union.hpp`
- [ ] `include/engine/query/where.hpp`
- [ ] `include/engine/rendering/bounding_box_renderer.hpp`
- [ ] `include/engine/rendering/collider_renderer.hpp`
- [ ] `include/engine/rendering/color_mesh_3d_renderer.hpp`
- [ ] `include/engine/rendering/color_mesh_model_3d.hpp`
- [ ] `include/engine/rendering/command/camera_uniform_render_command.hpp`
- [ ] `include/engine/rendering/command/clear_render_command.hpp`
- [ ] `include/engine/rendering/command/draw_color_mesh_render_command.hpp`
- [ ] `include/engine/rendering/command/draw_engine_view_command.hpp`
- [ ] `include/engine/rendering/command/draw_font_render_command.hpp`
- [ ] `include/engine/rendering/command/draw_skybox_command.hpp`
- [ ] `include/engine/rendering/command/draw_texture_mesh_render_command.hpp`
- [ ] `include/engine/rendering/command/draw_voxel_command.hpp`
- [ ] `include/engine/rendering/command/engine_view_composition_command.hpp`
- [ ] `include/engine/rendering/command/engine_view_pass_command.hpp`
- [ ] `include/engine/rendering/command/execute_engine_view_command.hpp`
- [ ] `include/engine/rendering/command/execute_snapshot_render_command.hpp`
- [ ] `include/engine/rendering/command/image_render_command.hpp`
- [ ] `include/engine/rendering/command/nine_slice_render_command.hpp`
- [ ] `include/engine/rendering/command/render_to_framebuffer_command.hpp`
- [ ] `include/engine/rendering/command/scissor_render_command.hpp`
- [ ] `include/engine/rendering/command/sprite_render_command.hpp`
- [ ] `include/engine/rendering/command/text_render_command.hpp`
- [ ] `include/engine/rendering/command/viewport_render_command.hpp`
- [ ] `include/engine/rendering/command/viewport_uniform_render_command.hpp`
- [ ] `include/engine/rendering/line_renderer_3d.hpp`
- [ ] `include/engine/rendering/model_3d_renderer.hpp`
- [ ] `include/engine/rendering/ray_renderer.hpp`
- [ ] `include/engine/rendering/render_command.hpp`
- [ ] `include/engine/rendering/rendering_behaviour.hpp`
- [ ] `include/engine/rendering/rendering_component.hpp`
- [ ] `include/engine/rendering/rendering_entity.hpp`
- [ ] `include/engine/rendering/shape_cast_renderer.hpp`
- [ ] `include/engine/rendering/skybox.hpp`
- [ ] `include/engine/rendering/transform_gizmo_3d.hpp`
- [ ] `include/engine/shadow_map/constants.hpp`
- [ ] `include/engine/shadow_map/contributor.hpp`
- [ ] `include/engine/shadow_map/mesh_filter.hpp`
- [ ] `include/engine/shadow_map/projection.hpp`
- [ ] `include/engine/shadow_map/result.hpp`
- [ ] `include/engine/voxel/cell.hpp`
- [ ] `include/engine/voxel/constants.hpp`
- [ ] `include/engine/voxel/geometry.hpp`
- [ ] `include/engine/voxel/graphics.hpp`
- [ ] `include/engine/voxel/model_3d.hpp`
- [ ] `include/engine/voxel/occlusion/algorithm.hpp`
- [ ] `include/engine/voxel/occlusion/cache.hpp`
- [ ] `include/engine/voxel/occlusion/result.hpp`
- [ ] `include/engine/voxel/packed_cell.hpp`
- [ ] `include/engine/world/biome.hpp`
- [ ] `include/engine/world/chunk_coordinate.hpp`
- [ ] `include/engine/world/chunk_filter.hpp`
- [ ] `include/engine/world/constants.hpp`
- [ ] `include/engine/world/generation_state.hpp`
- [ ] `include/engine/world/pass/surface_biome_distribution_pass.hpp`
- [ ] `include/engine/world/pass/surface_height_combination_pass.hpp`
- [ ] `include/engine/world/pass/surface_pass.hpp`
- [ ] `include/engine/world/surface_biome.hpp`
- [ ] `include/engine/world/voxel/biome.hpp`
- [ ] `include/engine/world/voxel/biome_generation_data.hpp`
- [ ] `include/engine/world/voxel/pass/prefab_pass.hpp`
- [ ] `include/engine/world/voxel/pass/strata_application_pass.hpp`
- [ ] `include/engine/world/voxel/pass/strata_generation_pass.hpp`
- [ ] `include/engine/world/voxel/strata.hpp`
- [ ] `include/exception.hpp`
- [ ] `include/file_utils.hpp`
- [ ] `include/geometry/axis_aligned_box.hpp`
- [ ] `include/geometry/color_mesh_2d.hpp`
- [ ] `include/geometry/constants.hpp`
- [ ] `include/geometry/mesh.hpp`
- [ ] `include/geometry/mesh_3d.hpp`
- [ ] `include/geometry/mesh_data.hpp`
- [ ] `include/geometry/mesh_filter.hpp`
- [ ] `include/geometry/mesh_intersection.hpp`
- [ ] `include/geometry/primitive_mesh.hpp`
- [ ] `include/geometry/ray.hpp`
- [ ] `include/geometry/texture_mesh_2d.hpp`
- [ ] `include/geometry/texture_mesh_3d.hpp`
- [ ] `include/graphics/color.hpp`
- [ ] `include/graphics/mesh/vertex_layouts.hpp`
- [ ] `include/graphics/opengl/index_buffer.hpp`
- [ ] `include/graphics/opengl/padding.hpp`
- [ ] `include/graphics/opengl/shader_storage_buffer.hpp`
- [ ] `include/graphics/opengl/state.hpp`
- [ ] `include/graphics/opengl/uniform.hpp`
- [ ] `include/graphics/opengl/uniform_buffer.hpp`
- [ ] `include/graphics/opengl/vertex_layout.hpp`
- [ ] `include/input/device_context.hpp`
- [ ] `include/input/input_state.hpp`
- [ ] `include/input/keyboard.hpp`
- [ ] `include/input/mouse.hpp`
- [ ] `include/math/constants.hpp`
- [ ] `include/math/domain_warp.hpp`
- [ ] `include/math/matrix.hpp`
- [ ] `include/math/perlin.hpp`
- [ ] `include/math/quaternion.hpp`
- [ ] `include/math/rect2d.hpp`
- [ ] `include/math/vector2.hpp`
- [ ] `include/math/vector3.hpp`
- [ ] `include/math/vector4.hpp`
- [ ] `include/network/constants.hpp`
- [ ] `include/network/local_node.hpp`
- [ ] `include/network/message.hpp`
- [ ] `include/network/network.hpp`
- [ ] `include/network/node.hpp`
- [ ] `include/network/node_router.hpp`
- [ ] `include/network/page_failure_limits.hpp`
- [ ] `include/network/transfer.hpp`
- [ ] `include/network/types.hpp`
- [ ] `include/primitive3d/mesh.hpp`
- [ ] `include/sparkle.hpp`
- [ ] `include/sparkle_core.hpp`
- [ ] `include/sparkle_graphics.hpp`
- [ ] `include/system/argument_parser.hpp`
- [ ] `include/system/command_parser.hpp`
- [ ] `include/system/translator.hpp`
- [ ] `include/threading/task.hpp`
- [ ] `include/threading/task_group.hpp`
- [ ] `include/type/activation_status.hpp`
- [ ] `include/type/alignment.hpp`
- [ ] `include/type/focus_mode.hpp`
- [ ] `include/type/orientation.hpp`
- [ ] `include/type/uuid.hpp`
- [ ] `include/ui/layout/form_layout.hpp`
- [ ] `include/ui/layout/grid_layout.hpp`
- [ ] `include/ui/layout/layout.hpp`
- [ ] `include/ui/layout/linear_layout.hpp`
- [ ] `include/ui/text_model_view.hpp`
- [ ] `include/ui/view_region.hpp`
- [ ] `include/ui/widget/animation_label.hpp`
- [ ] `include/ui/widget/command_panel.hpp`
- [ ] `include/ui/widget/container_widget.hpp`
- [ ] `include/ui/widget/debug_overlay.hpp`
- [ ] `include/ui/widget/dynamic_text_label.hpp`
- [ ] `include/ui/widget/engine_widget.hpp`
- [ ] `include/ui/widget/message_box.hpp`
- [ ] `include/ui/widget/panel.hpp`
- [ ] `include/ui/widget/popup_widget.hpp`
- [ ] `include/ui/widget/progress_bar.hpp`
- [ ] `include/ui/widget/prompt_panel.hpp`
- [ ] `include/ui/widget/scalable_widget.hpp`
- [ ] `include/ui/widget/screen.hpp`
- [ ] `include/ui/widget/spacer_widget.hpp`
- [ ] `include/ui/widget/toggle_switch.hpp`
- [ ] `include/ui/widget/tooltip.hpp`

</details>

### Verification and next action

- Read relevant implementation excerpts and test declarations for collision, physics, selection, model view, text edit and window focus. No tests were executed in this review. Existing regression/golden and performance coverage must be preserved.
- Direct Git checkout is blocked by DNS resolution in the execution environment; the GitHub connector can read files and publish documentation. No local build or formatting result is claimed.
- Continue with the remaining declarations and deeper implementation reviews, tracking each class and its nested state; prioritize R01, R06 and R07 as concrete findings, and complete the cross-class design for SPK-73 and grounding before changing contracts. Class-level architecture approval remains required. Do not treat the absence of a finding during screening as approval.


## Correction checkpoint — 2026-12-13

The maintainer requested correction of the findings in the existing PR #152. The concrete previously presented reductions and local implementation fixes were applied in the same branch; broader cross-class design and performance-dependent candidates are not treated as approved merely by this correction request.

| Finding | Current status |
| --- | --- |
| R01 | Implemented: removed ChunkCollider and its header, migrated known consumers to MeshCollider. Preserved all existing test and golden scenario identifiers; previously paired tests now exercise the same implementation. No golden references were changed. |
| R02 | Partial: centralized the acquisition/update of ground support, reverse relation, subscription and notification in PhysicsComponent3D. Kept lifetime checks after OnUngrounded and the active-body working set. Its index performance and remaining cross-class ground-source watches still require review. |
| R06 | Implemented for the reported throwing observer paths: complete the group indicator transition, restore the synchronization flag, publish RadioButton-level notifications after the transition, and rethrow the first observer failure. Regression tests cover both selection and mandatory-selection restoration. Direct indicator and activation subscriptions remain observable during their own mutations; arbitrary reentrant structural edits are outside this correction. |
| R07 | Implemented: restore NumericSpinBox synchronization on exceptional text updates, with a regression test for subsequent valid edits. |
| R08 | Implemented: RaycastService retains only the BVH it queries; removed the EngineHeadless friendship. |
| R09 | Partial: linear and angular shape casting share hit ordering and report sorting; the dependency and public result scoping remain to be designed. |
| R10 | Documented: service pointers are borrowed and access must be externally serialized with engine destruction. No synchronization or lifetime extension is introduced. |
| R14 | Implemented: ModelView uses a single item record containing the widget and bound row. Stable selection identity and current row are retained. |
| R16 | Implemented: SpriteSheet retains only grid dimensions, computes UV sections on demand, exposes spriteCount(), and returns unit, sprite and bulk sprites by value. Empty-sheet and generated-section tests added. Bulk retrieval allocates on request; use spriteCount() or sprite(id) where appropriate. This is a public return-type/API change, with no forwarding header or reference compatibility layer. |
| R19 | Implemented: Window::State::Impl owns one focus record per channel, containing the widget and its lifetime contracts. |
| R03–R05, R11–R13, R15, R17–R18, R20–R24 | Open: need deeper design, consumer analysis, profiling or clarification of semantics. Channel remains at 16 direct members, not the approved target of six; SPK-73 is still open. |

Implementation commits: [a6e30f3](https://github.com/EreliaStudio/Sparkle/commit/a6e30f31dce567e6b35d130c4930155fbb07bf71), [6f54f68](https://github.com/EreliaStudio/Sparkle/commit/6f54f683eaf373a3394d71d82af46c13ed00229b), [b0536e1](https://github.com/EreliaStudio/Sparkle/commit/b0536e1539ae1c02e8f722811dae19bb756639fb), and the subsequent notification-order correction.

Verification: static source and consumer review through the GitHub connector. Default-branch code search plus the known PR changes were used for ChunkCollider consumer discovery; a local recursive checkout search was not available. Local Git checkout remains blocked by DNS resolution and pinned clang-format is unavailable locally. No local build, formatter or test pass is claimed. CI on the final revision is required before review/merge. The PR remains draft. The declaration-screening tracker above remains a historical checkpoint; this does not complete the repository-wide class audit.


## Declaration screening completion — 2026-12-13

Reviewed revision: [99180de](https://github.com/EreliaStudio/Sparkle/tree/99180dec87e278cb16edacf1db5205d4ea1348a9). The current canonical AGENTS.md matches the repository root. Read the current A1–A18, draft coding style, workflow and relevant feature pages; verify the implementation against this PR rather than the older feature-page links.

This continuation screened all 219 previously pending header paths. The original 143 screened paths include the subsequently deleted ChunkCollider header. The current tree contains **361 headers and 247 .cpp files**; all 361 active header paths now have a first declaration/state screening across the two checkpoints. This does **not** certify every class, public operation, nested type, inline implementation or translation unit. Some earlier declarations have since changed. Focused source and test inspection below supplements the screening; a complete implementation audit remains open.

### Additional findings

| ID | Priority | Status | Class | Rules | Evidence and proposal |
| --- | --- | --- | --- | --- | --- |
| R25 | High | Confirmed exact duplication | ContainComponent / ContainBehaviour | A5, A12, A18 | [ContainComponent](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/engine/query/contain_component.hpp) and [ContainBehaviour](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/engine/query/contain_behaviour.hpp) are both 116 lines and compare equal after replacing Component/component with Behaviour/behaviour. Implement one attachment-filtering and subscription mechanism with only the attachment-family operations varying. Keep type, regex and predicate forms and reactive invalidation. Do not introduce a runtime interface or two new stateful wrappers merely to share code. Review public naming separately. Existing [registry query tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Unit/engine/registry_query_test.cpp#L378-L475) cover both families. |
| R26 | High | Confirmed exceptional exit path (static) | ScalableWidget | A5, A11, A17 | [constraint bypass and application](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/ui/widget/scalable_widget.cpp#L219-L238) set _applyingConstraints, call Widget::setGeometry and clear the flag only on success. [GeometryStateTrait](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/design_pattern/trait/geometry_state_trait.hpp#L28-L43) invokes virtual hooks without catching exceptions; [Widget](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/ui/widget.cpp#L386-L395) delegates to the derived geometry hook. A throwing hook can leave constraints permanently bypassed. Centralize the temporary guard and restore its previous value on all exits; test a derived throwing hook followed by a constrained resize. No new persistent state is needed. |
| R27 | High | Confirmed generic type mismatch (static) | Profiler::Statistic | A4, A13, A15 | [rolling-statistic declarations](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/diagnostics/profiler.hpp#L65-L115) uses std::map<TType, RollingStatisticType> despite the key being a sample count, and the const overload accepts const TType& rather than size_t. This conflates the measured quantity and window length; instantiating the non-const accessor for chrono::duration cannot implicitly convert size_t to duration. Use std::size_t keys and size_t in both overloads. Extend [profiler tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Unit/diagnostics/profiler_test.cpp#L16-L55) with duration and floating samples. Existing integer examples do not exercise this mismatch. |
| R28 | Medium | Confirmed derivable state | Profiler::Statistic | A15 | [insert and accessors](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/diagnostics/profiler.hpp#L117-L166) maintain _average alongside _total and _nbSample. Return the mean by value, preserving empty and single-sample semantics and the existing arithmetic contract; retain historical extrema and configured aggregates. This changes average()'s reference return type. Review users of stable references before applying. |
| R29 | Medium | Confirmed redundant flag | Profiler::TimeMeasurement | A15, A17 | [start, stop and isRunning](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/diagnostics/profiler.cpp#L66-L97) maintain _running in lockstep with the private Chronometer, which already exposes isRunning(). Use the chronometer as the single authority for manual timing. Preserve _activeScopes, mutex, independent RAII scopes and exception contract; existing [concurrent scope tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Unit/diagnostics/profiler_test.cpp#L113-L225) must pass. |
| R30 | Low | Confirmed representational simplification | Chronometer | A15, A18 | [state and transitions](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/core/platform/chronometer.hpp#L14-L70) use TimePoint plus a boolean to distinguish running from stopped. Represent the start as optional<TimePoint>, with absence meaning stopped; retain accumulated duration. Preserve start/reset/stop semantics, including zero duration and repeated start/stop. Review [timer tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Unit/core/timer_test.cpp). This reduces direct state fields, not necessarily sizeof(Chronometer). |
| R31 | High | Confirmed split invariant / exceptional path (static) | PolymorphicContainer | A4, A11, A15 | [register and unregister](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/container/polymorphic_container.hpp#L279-L319) populate _elementGenerations and _typeidsPerElement before transferring ownership to _elements. Allocation failure between those mutations can leave index entries for an unowned or destroyed object. The three type-cache structures also require coordinated removal. Keep registration generation (address reuse protection), fast type queries and the documented removal-observer timing; make registration transactional and consider a per-element metadata record if it genuinely removes coordination. Do not remove indexes without benchmarks. Review reentrant removal separately; [container tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Unit/container/polymorphic_container_test.cpp#L313-L390) cover cache purge and observer timing, not allocation failure. |
| R32 | High | Confirmed unbounded lifecycle cache; stale binding risk | Uniform<T> | A4, A8, A15 | [binding cache](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/graphics/opengl/uniform.hpp#L167-L209) stores locations in a mutable map keyed by raw Window::Surface* and logical program ID, validates program generation/native name, but never removes surface entries. Surface addresses and native names can be reused; no surface incarnation is included. Prefer the owning native program instance or surface-owned cache for locations, or use explicit surface identity/lifetime invalidation if keeping the cache. Verify actual render-thread ownership rather than assuming a data race. Extend [uniform tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Graphics/Integration/graphics/opengl/uniform_test.cpp#L209-L237) with destruction/recreation, and preserve relink handling. |
| R33 | Medium | Confirmed redundant state | IndexBuffer::State | A11, A15 | [State](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/graphics/opengl/index_buffer.hpp#L31-L76) stores optional index Type and stride. [setType and clearConfiguration](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/graphics/opengl/index_buffer.cpp#L13-L84) derive stride exclusively via _typeSize(Type) and reset it to zero for no type. Remove _stride; compute stride from _type in the State accessor and reuse it for validation/count. Keep immutable GPU-state snapshots and zero stride when unconfigured. [buffer resource tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Graphics/Integration/graphics/opengl/buffer_resources_test.cpp#L210-L258) already cover type/stride/configuration. |
| R34 | Medium | Confirmed duplicate setting / candidate for variant state | ToggleSwitch | A2, A4, A15 | [thumb initialization](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/ui/widget/toggle_switch.cpp#L17-L27) sets the Panel's corner size from _thumbCornerSize; [setThumbCornerSize](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/ui/widget/toggle_switch.cpp#L327-L335) stores the same setting in both places. The Panel owns the authoritative value; derive size hints and getter from _thumb.cornerSize(), retaining the explicit default. The paired checked/unchecked Texture and SpriteSheet pointers also duplicate the same address for nine-slice mode; consider a coherent background representation with explicit render mode, not a dynamic_cast that would change the semantics of the Texture overload. Keep animation state while needed for interpolation. See [toggle tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Graphics/Unit/ui/widget/toggle_switch_test.cpp). |
| R35 | Medium | Confirmed parallel representation | CommandPanel | A11, A15, A18 | [addButton and removal](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/ui/widget/command_panel.cpp#L89-L143) retain a name-to-button map and a second ordered vector of names. The layout resolves every name through the map; insertion pushes the order entry before map insertion, so a failed allocation can leave an invalid name. For typically small command panels, prefer one ordered vector of records containing name and owning button, with lookup via the same collection; measure if a secondary index is demonstrably needed. Preserve order and duplicate/missing-name behavior in [command panel tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Graphics/Unit/ui/widget/command_panel_test.cpp#L61-L155). |
| R36 | Medium | Confirmed duplicated mechanism / design candidate | Task<T> / Task<void> | A8, A12, A18 | [Task and specialization](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/threading/task.hpp#L42-L412) repeat status enum, atomic status, exception storage, completion mutex/provider, waiting, subscription and settlement checks. Only the result payload/return API intrinsically differs. Review a common settlement mechanism parameterized by result storage, keeping the public Answer/Status contracts and coroutine behavior. Do not infer completion from optional<T> or remove atomic publication. Existing [task tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Unit/threading/task_test.cpp) cover concurrent subscribe/settle, move-only results, retained answers and void results; keep them intact. |
| R37 | Medium | Candidate — retained lifetime dependencies | ExecuteEngineViewCommand | A8, A16 | [declaration](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/engine/rendering/command/execute_engine_view_command.hpp#L13-L35) retains _lightChannel and _lightSelection. [execution](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/engine/rendering/command/execute_engine_view_command.cpp#L13-L49) checks them at construction but never reads them during execution. Audit whether captured commands already own the exact channel/selection or whether these fields intentionally extend their lifetime for custom contributors. If the former, remove both constructor inputs and members; do not break weak capture consumers or snapshot lifetime. Test retained snapshots after view removal. |
| R38 | High | Candidate — context/entity incarnation lifetime | Query / ContainComponent / ContainBehaviour | A5, A6, A7, A15 | [Query cache](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/engine/query/query.hpp#L50-L90) retains per-context cached sets and [attachment subscriptions](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/engine/query/contain_component.hpp#L23-L79) retain per-context maps keyed by entity pointers. Subscriptions are removed only during execute; _subscribe skips an address already present without checking the contracts' validity. A destroyed entity replaced at the same address before recomputation can leave expired subscriptions. Confirm with deterministic same-address recreation and context destruction/reuse tests, then use lifetime-bound identity or contract validity and explicit context retirement. Avoid replacing event-driven queries with polling. |
| R39 | Low | Confirmed duplicated layout construction | Voxel::Graphics / DrawVoxelCommand | A4, A12 | [Graphics::bind](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/engine/voxel/graphics.cpp#L70-L92) and [DrawVoxelCommand::_buildLayout](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/engine/rendering/command/draw_voxel_command.cpp#L87-L96) both build a voxel MeshBuffer and bind mesh vertex/index bytes. Reuse a single existing or domain-specific construction operation if it removes duplication while preserving the distinct empty-mesh contracts (optional vs empty layout). Geometry, palette, render layouts and material remap are not interchangeable; do not delete useful GPU caches solely to reduce member count. |
| R40 | Low | Candidate — common replication mechanism | PublishableEntity2D / PublishableEntity3D | A11, A12 | [2D](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/engine/publishable_entity2d.cpp#L5-L52) and [3D](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/src/engine/publishable_entity3d.cpp#L5-L53) repeat transform subscription and internal part registration. Only serialization differs. Consider factoring only substantial common lifetime/registration logic; keep distinct 2D and 3D wire formats, including 2D depth. If the extraction adds more complexity than it removes, retain the two small concrete classes. See [replication tests](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/tests/Core/Integration/engine/publishable_entity_test.cpp#L127-L184). |
| R41 | High | Confirmed signed arithmetic overflow path (static) | NumericSpinBox | A11, A12 | [increase/decrease](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/ui/widget/numeric_spin_box.hpp#L242-L261) evaluate _value + _step and _value - _step directly. For signed int at its limit, this can invoke undefined behavior; unsigned types wrap. [SpinBox](https://github.com/EreliaStudio/Sparkle/blob/99180dec87e278cb16edacf1db5205d4ea1348a9/include/ui/widget/spin_box.hpp#L42-L90) already has saturating arithmetic. Decide whether numeric editing should saturate or reject out-of-range steps (and preserve accepted floating non-finite tokens). Reuse the common arithmetic only after that contract is approved. Add min/max and negative-step tests; this is separate from R07's exception recovery. |

### Structures to retain unless a concrete defect is demonstrated

- Asset::Manager: active dependency stack and published asset collection serve different purposes; the RAII ActiveLoad is a meaningful guard, not a complexity-hiding wrapper.
- JSON::Value, Reader, Catalog: value representation, contextual error reporting and validated catalog construction are distinct responsibilities. Retain them. Reader's source lifetime remains a contract to verify.
- ThreadSafeQueue, ThreadSafeFIFO and ThreadSafeSet: similar endpoint/notification plumbing, but single-pop vs bulk-drain and deduplication semantics genuinely differ. Avoid one generic container that obscures these contracts. Shared state exists to preserve endpoint lifetime.
- Histogram and RollingStatistic: historical sample count and running sum enable efficient accumulation; do not remove them just because some values could be recomputed by scanning.
- GPUResource and render command compositions: retain direct constituents (ImageRenderCommand/SpriteRenderCommand, MeshBuffer, CameraUniformRenderCommand). Captured handles and shader buffers may have independent lifetime or GPU-use purposes. State restoration scopes are legitimate RAII.
- Perlin: permutation and octave tables are computation caches in a hot sampling path; retain unless measurement justifies a different representation. DomainWarp directly composes three noise sources. Math value types have no unnecessary manager layer.
- Geometry::Mesh and MeshData: immutable shared data with builder ownership and stable resource identity are meaningful. Do not conflate GPU layout meshes with geometry used for collision.
- World generation: GenerationState's completion mask and pending answers express different temporal facts; Strata::Grid's shared layer/profile storage can avoid repeated allocations. Inspect lifetime and locking in implementations before modifying.
- Layout and event records: small value records, intrinsic traits and fixed-grid specializations appear coherent at declaration level. Grid dimensions can exist independently of occupied cells.
- PopupWidget and Tooltip: visible/open state is not automatically equivalent to inherited widget activation (Tooltip remains active while its visual children are hidden). Do not remove those flags without specifying the visibility contract.
- Native platform window: destruction-in-progress protects reentrant native callbacks and pending exception carries errors across the native callback boundary; keep these separate from closure-request state.

### Coverage ledger

| Status | Count |
| --- | ---: |
| Active header paths screened at least once | 361 |
| Previously screened and subsequently removed | 1 |
| Additional paths screened in this continuation | 219 |
| Active header paths not yet screened | 0 |
| Current source-tree .cpp paths inventoried | 247 |
| Additional findings | 17 |
| Cumulative findings (including corrected and conditional candidates) | 41 |

<details>
<summary>219 additional screened header paths (declaration/state level)</summary>

- `include/asset/factory.hpp`
- `include/asset/manager.hpp`
- `include/concept.hpp`
- `include/container/byte_view.hpp`
- `include/container/flags.hpp`
- `include/container/grid_2d.hpp`
- `include/container/histogram.hpp`
- `include/container/json/catalog.hpp`
- `include/container/json/concepts.hpp`
- `include/container/json/error.hpp`
- `include/container/json/object.hpp`
- `include/container/json/reader.hpp`
- `include/container/polymorphic_container.hpp`
- `include/container/priority_queue.hpp`
- `include/container/rolling_statistic.hpp`
- `include/container/thread_safe_fifo.hpp`
- `include/container/thread_safe_queue.hpp`
- `include/container/thread_safe_set.hpp`
- `include/core/context/render_context.hpp`
- `include/core/context/update_context.hpp`
- `include/core/event/event.hpp`
- `include/core/event/event_dispatcher.hpp`
- `include/core/event/platform_request.hpp`
- `include/core/event/record.hpp`
- `include/core/event/render_request.hpp`
- `include/core/event/update_request.hpp`
- `include/core/platform/chronometer.hpp`
- `include/core/platform/clipboard.hpp`
- `include/core/platform/controlled_timer.hpp`
- `include/core/platform/message_queue.hpp`
- `include/core/platform/system_timer.hpp`
- `include/core/platform/timer.hpp`
- `include/core/platform/wake_event.hpp`
- `include/core/platform/window.hpp`
- `include/core/window_surface_render_target.hpp`
- `include/design_pattern/publishable.hpp`
- `include/design_pattern/singleton.hpp`
- `include/design_pattern/trait/geometry_state_trait.hpp`
- `include/design_pattern/trait/memento_trait.hpp`
- `include/design_pattern/trait/name_trait.hpp`
- `include/design_pattern/trait/query_source_trait.hpp`
- `include/design_pattern/trait/render_snapshot_contributor_trait.hpp`
- `include/design_pattern/trait/resizeable_trait.hpp`
- `include/design_pattern/trait/statefull_trait.hpp`
- `include/design_pattern/trait/updatable_by_device_trait.hpp`
- `include/design_pattern/trait/updatable_trait.hpp`
- `include/design_pattern/trait/versioned_trait.hpp`
- `include/diagnostics/logger.hpp`
- `include/diagnostics/profiler.hpp`
- `include/engine/collision/constants.hpp`
- `include/engine/collision/hit.hpp`
- `include/engine/collision/penetration_solver.hpp`
- `include/engine/collision/shape_cast.hpp`
- `include/engine/constants.hpp`
- `include/engine/light/channel.hpp`
- `include/engine/light/constants.hpp`
- `include/engine/light/frustum.hpp`
- `include/engine/light/prioritizer.hpp`
- `include/engine/light/selection.hpp`
- `include/engine/light/shadow_filter.hpp`
- `include/engine/physics/physics_constants.hpp`
- `include/engine/publishable_attachment.hpp`
- `include/engine/publishable_behaviour.hpp`
- `include/engine/publishable_component.hpp`
- `include/engine/publishable_entity2d.hpp`
- `include/engine/publishable_entity3d.hpp`
- `include/engine/query/contain_behaviour.hpp`
- `include/engine/query/contain_component.hpp`
- `include/engine/query/exclude.hpp`
- `include/engine/query/from.hpp`
- `include/engine/query/intersect.hpp`
- `include/engine/query/operations.hpp`
- `include/engine/query/query_operations.hpp`
- `include/engine/query/union.hpp`
- `include/engine/query/where.hpp`
- `include/engine/rendering/bounding_box_renderer.hpp`
- `include/engine/rendering/collider_renderer.hpp`
- `include/engine/rendering/color_mesh_3d_renderer.hpp`
- `include/engine/rendering/color_mesh_model_3d.hpp`
- `include/engine/rendering/command/camera_uniform_render_command.hpp`
- `include/engine/rendering/command/clear_render_command.hpp`
- `include/engine/rendering/command/draw_color_mesh_render_command.hpp`
- `include/engine/rendering/command/draw_engine_view_command.hpp`
- `include/engine/rendering/command/draw_font_render_command.hpp`
- `include/engine/rendering/command/draw_skybox_command.hpp`
- `include/engine/rendering/command/draw_texture_mesh_render_command.hpp`
- `include/engine/rendering/command/draw_voxel_command.hpp`
- `include/engine/rendering/command/engine_view_composition_command.hpp`
- `include/engine/rendering/command/engine_view_pass_command.hpp`
- `include/engine/rendering/command/execute_engine_view_command.hpp`
- `include/engine/rendering/command/execute_snapshot_render_command.hpp`
- `include/engine/rendering/command/image_render_command.hpp`
- `include/engine/rendering/command/nine_slice_render_command.hpp`
- `include/engine/rendering/command/render_to_framebuffer_command.hpp`
- `include/engine/rendering/command/scissor_render_command.hpp`
- `include/engine/rendering/command/sprite_render_command.hpp`
- `include/engine/rendering/command/text_render_command.hpp`
- `include/engine/rendering/command/viewport_render_command.hpp`
- `include/engine/rendering/command/viewport_uniform_render_command.hpp`
- `include/engine/rendering/line_renderer_3d.hpp`
- `include/engine/rendering/model_3d_renderer.hpp`
- `include/engine/rendering/ray_renderer.hpp`
- `include/engine/rendering/render_command.hpp`
- `include/engine/rendering/rendering_behaviour.hpp`
- `include/engine/rendering/rendering_component.hpp`
- `include/engine/rendering/rendering_entity.hpp`
- `include/engine/rendering/shape_cast_renderer.hpp`
- `include/engine/rendering/skybox.hpp`
- `include/engine/rendering/transform_gizmo_3d.hpp`
- `include/engine/shadow_map/constants.hpp`
- `include/engine/shadow_map/contributor.hpp`
- `include/engine/shadow_map/mesh_filter.hpp`
- `include/engine/shadow_map/projection.hpp`
- `include/engine/shadow_map/result.hpp`
- `include/engine/voxel/cell.hpp`
- `include/engine/voxel/constants.hpp`
- `include/engine/voxel/geometry.hpp`
- `include/engine/voxel/graphics.hpp`
- `include/engine/voxel/model_3d.hpp`
- `include/engine/voxel/occlusion/algorithm.hpp`
- `include/engine/voxel/occlusion/cache.hpp`
- `include/engine/voxel/occlusion/result.hpp`
- `include/engine/voxel/packed_cell.hpp`
- `include/engine/world/biome.hpp`
- `include/engine/world/chunk_coordinate.hpp`
- `include/engine/world/chunk_filter.hpp`
- `include/engine/world/constants.hpp`
- `include/engine/world/generation_state.hpp`
- `include/engine/world/pass/surface_biome_distribution_pass.hpp`
- `include/engine/world/pass/surface_height_combination_pass.hpp`
- `include/engine/world/pass/surface_pass.hpp`
- `include/engine/world/surface_biome.hpp`
- `include/engine/world/voxel/biome.hpp`
- `include/engine/world/voxel/biome_generation_data.hpp`
- `include/engine/world/voxel/pass/prefab_pass.hpp`
- `include/engine/world/voxel/pass/strata_application_pass.hpp`
- `include/engine/world/voxel/pass/strata_generation_pass.hpp`
- `include/engine/world/voxel/strata.hpp`
- `include/exception.hpp`
- `include/file_utils.hpp`
- `include/geometry/axis_aligned_box.hpp`
- `include/geometry/color_mesh_2d.hpp`
- `include/geometry/constants.hpp`
- `include/geometry/mesh.hpp`
- `include/geometry/mesh_3d.hpp`
- `include/geometry/mesh_data.hpp`
- `include/geometry/mesh_filter.hpp`
- `include/geometry/mesh_intersection.hpp`
- `include/geometry/primitive_mesh.hpp`
- `include/geometry/ray.hpp`
- `include/geometry/texture_mesh_2d.hpp`
- `include/geometry/texture_mesh_3d.hpp`
- `include/graphics/color.hpp`
- `include/graphics/mesh/vertex_layouts.hpp`
- `include/graphics/opengl/index_buffer.hpp`
- `include/graphics/opengl/padding.hpp`
- `include/graphics/opengl/shader_storage_buffer.hpp`
- `include/graphics/opengl/state.hpp`
- `include/graphics/opengl/uniform.hpp`
- `include/graphics/opengl/uniform_buffer.hpp`
- `include/graphics/opengl/vertex_layout.hpp`
- `include/input/device_context.hpp`
- `include/input/input_state.hpp`
- `include/input/keyboard.hpp`
- `include/input/mouse.hpp`
- `include/math/constants.hpp`
- `include/math/domain_warp.hpp`
- `include/math/matrix.hpp`
- `include/math/perlin.hpp`
- `include/math/quaternion.hpp`
- `include/math/rect2d.hpp`
- `include/math/vector2.hpp`
- `include/math/vector3.hpp`
- `include/math/vector4.hpp`
- `include/network/constants.hpp`
- `include/network/local_node.hpp`
- `include/network/message.hpp`
- `include/network/network.hpp`
- `include/network/node.hpp`
- `include/network/node_router.hpp`
- `include/network/page_failure_limits.hpp`
- `include/network/transfer.hpp`
- `include/network/types.hpp`
- `include/primitive3d/mesh.hpp`
- `include/sparkle.hpp`
- `include/sparkle_core.hpp`
- `include/sparkle_graphics.hpp`
- `include/system/argument_parser.hpp`
- `include/system/command_parser.hpp`
- `include/system/translator.hpp`
- `include/threading/task.hpp`
- `include/threading/task_group.hpp`
- `include/type/activation_status.hpp`
- `include/type/alignment.hpp`
- `include/type/focus_mode.hpp`
- `include/type/orientation.hpp`
- `include/type/uuid.hpp`
- `include/ui/layout/form_layout.hpp`
- `include/ui/layout/grid_layout.hpp`
- `include/ui/layout/layout.hpp`
- `include/ui/layout/linear_layout.hpp`
- `include/ui/text_model_view.hpp`
- `include/ui/view_region.hpp`
- `include/ui/widget/animation_label.hpp`
- `include/ui/widget/command_panel.hpp`
- `include/ui/widget/container_widget.hpp`
- `include/ui/widget/debug_overlay.hpp`
- `include/ui/widget/dynamic_text_label.hpp`
- `include/ui/widget/engine_widget.hpp`
- `include/ui/widget/message_box.hpp`
- `include/ui/widget/panel.hpp`
- `include/ui/widget/popup_widget.hpp`
- `include/ui/widget/progress_bar.hpp`
- `include/ui/widget/prompt_panel.hpp`
- `include/ui/widget/scalable_widget.hpp`
- `include/ui/widget/screen.hpp`
- `include/ui/widget/spacer_widget.hpp`
- `include/ui/widget/toggle_switch.hpp`
- `include/ui/widget/tooltip.hpp`

</details>

### Verification and next action

This commit updates the review report only, as requested. No new C++ modifications, golden replacements, or tests were executed in this review. Read implementation excerpts and existing test cases for the new findings; the initially guessed standalone IndexBuffer test path does not exist, and its actual coverage is in buffer_resources_test.cpp, which was inspected. The previous DNS/pinned-formatter limitation remains; no local build or format result is claimed. Continue class-by-class implementation and call-site review, prioritize the confirmed R25–R27, R29, R31–R33 and R41 defects, complete SPK-73, and verify exact PR revision CI. Approval and performance/lifetime evidence are required before changing public contracts or removing synchronization/caches.

## Second correction checkpoint — 2026-12-13

The maintainer requested implementation after the full declaration screening. The selected concrete changes were recorded in SPK-74. This checkpoint is not a completed implementation audit or merge approval.

| Finding | Status |
| --- | --- |
| R25 | Implemented: one ContainAttachment template with an explicit compile-time attachment family and public ContainComponent/ContainBehaviour aliases; existing headers define these aliases, not obsolete-path forwarding headers. Preserve type, regex, predicate and reactive behavior. |
| R26 | Implemented: use a single exception-safe geometry bypass operation, restoring the prior guard value on every exit. Added throwing-hook regression. |
| R27–R29 | Implemented: rolling windows keyed by size_t, both overloads use sample counts; average is derived and returned by value (zero and single-sample semantics retained); manual timing state derived from Chronometer, preserving scope tracking. RollingStatistic now divides non-arithmetic totals by a count rather than by another sample value. Added duration/floating window coverage. Existing signed arithmetic behavior in the summary calculation is not broadened by this refactor. |
| R30 | Implemented: optional start time replaces the separate running flag; added repeated start/stop/reset coverage. This is a representational simplification, not a measured size reduction. |
| R31 | Implemented for metadata and exceptional registration: one per-element metadata record includes generation and type hits; rollback on allocation failure, including positive-cache insertion; attachment name subscription is removed when ownership was not committed. Keep cached type lookup, generation checks and callback ordering. Arbitrary reentrant removal and fault-injection tests remain open. |
| R32 | Implemented: Uniform no longer owns a per-surface/program map. Each native linked program instance owns its location cache; RenderContext observes it weakly. Relinking replaces the cache and invalidates stale contexts, destruction releases it; no mutex added to the per-surface GPU execution path. Added regression for stale binding after relink; existing multi-surface coverage retained. |
| R33 | Implemented: derive stride from optional IndexBuffer::Type, preserving zero stride when unconfigured. Existing buffer tests cover all configured types. |
| R34 | Implemented: derive thumb corner size from Panel; each background is an exclusive image-section or nine-slice representation instead of duplicate texture pointers. Added overload transition regression. Preserve animation and style API. |
| R35 | Implemented: ordered vector of named owning button records; name lookup is linear, appropriate for small command panels but not benchmarked. Preserve insertion order and public errors. |
| R36 | Open: shared Task<T>/Task<void> settlement redesign needs concurrency and coroutine review. |
| R37 | Open: explicit retained light capture ownership may be required by custom snapshot contributors. No fields removed without a lifetime contract. |
| R38 | Partial: renew expired attachment subscriptions when a reused entity address is encountered. Added deterministic optional-storage reuse regression. Context-level retirement and cache lifecycle remain open. |
| R39 | Implemented: shared Voxel::Graphics::createLayout operation; preserves optional empty layout in Graphics and empty configured layout in DrawVoxelCommand. |
| R40 | Open: small 2D/3D replication classes retain distinct wire formats; abstraction has not yet been justified. |
| R41 | Implemented: SpinBox and NumericSpinBox share the existing saturating integral arithmetic in math/saturated_arithmetic.hpp. Negative steps retain their directional semantics, floating arithmetic is unchanged. Added signed/unsigned boundary tests. |

Implementation commits: [8feea09](https://github.com/EreliaStudio/Sparkle/commit/8feea0940f6fa6812ba2bc701d3ce3b889af8571), [3a33075](https://github.com/EreliaStudio/Sparkle/commit/3a330758a3fafc277e58c7066095650f7e48503a), [d23756f](https://github.com/EreliaStudio/Sparkle/commit/d23756f3436096a7224eeb6f31a8c3943f412670), followed by final consistency corrections and this report. Prior unresolved R03–R05 and other candidates remain open, including SPK-73. No golden references changed.

Verification: reviewed the changed source via the GitHub connector, and ran isolated C++23 language checks for duration/count arithmetic, projected string/string_view lookup and nested friend access. These are not a build or test run of Sparkle. Local Git checkout remains blocked by DNS and clang-format is unavailable. The preceding code revision's CI was cancelled; require successful checks on the final head. The maintainer's broad request was interpreted as implementation authorization for the concrete findings, without a separate class-by-class approval cycle; this is recorded in SPK-74. No merge performed.
