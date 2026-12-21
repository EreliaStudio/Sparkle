# Granular targets, tests and vcpkg packages

## Authorization and governing baseline

On 2026-12-20, the maintainer explicitly authorized autonomous implementation and pushes to PR #156, with review after delivery. This direct authorization is the task-specific exception to the usual per-class architecture approval gate. No matching Linear Epic or Story was found.

The approved architecture principles A1–A18 and workflow from KnowledgeBase revision `7bc7bdfbd61fb035fcc621fd9ea6c6ded681c50d` apply temporarily. The rebuilt KnowledgeBase documents marked Draft are ignored for this task. C++ changes follow the surrounding Sparkle source and the repository's pinned formatter.

## Outcome and scope

Split Sparkle into the smallest cohesive family targets supported by the real include and link graph. Umbrellas compose families; they do not hide a monolithic binary. Do not split classes or families when doing so would only move a cycle into CMake.

`spk::Simulation` is the runtime without graphics. `spk::Engine` is the graphical runtime derived from Simulation. `EngineHeadless` and `EngineConstants` are intentionally renamed to `Simulation` and `SimulationConstants`, including their main files, targets, tests and packages. Historical audit documents are not rewritten.

## Core family graph

`sparkle_core` / `sparkle::core` is an interface umbrella. Its leaf targets are:

| Target | Responsibility | Direct internal dependencies |
| --- | --- | --- |
| `sparkle_base` | Exceptions, concepts and file utilities | None |
| `sparkle_type` | Basic value types, including colors and UUID | None |
| `sparkle_contract` | ContractProvider and LifeCycle | None |
| `sparkle_container` | Containers and JSON | contract, base |
| `sparkle_math` | Vectors, matrices, quaternions and their JSON conversion | container, base |
| `sparkle_grid` | Grid2D and its Vector2UInt API | container, math |
| `sparkle_design_pattern` | Publishable and general traits | container, contract, base, math, type |
| `sparkle_timing` | Chronometer and timers | base |
| `sparkle_diagnostics` | Logger, profiler and exception logging | container, contract, base, timing |
| `sparkle_geometry` | Meshes, BVH, rays and Camera3D | container, contract, base, math, type |
| `sparkle_primitive3d` | Primitive mesh factories | geometry |
| `sparkle_asset` | Asset factories and manager | container, base |
| `sparkle_system` | Argument/command parsers and translator | container, base, diagnostics |
| `sparkle_threading` | Tasks and worker pool | contract, base |
| `sparkle_context` | UpdateContext | diagnostics |

The JSON direction is intentionally `math -> container/json`: math owns how its vectors are encoded and decoded. `object.hpp` remains the JSON umbrella. `Grid2D` is separate because its public API and storage use `Vector2UInt`; this removes the reverse `container -> math` dependency without moving vector serialization.

`Camera3D` belongs to geometry because it consumes `Geometry::Ray` and `CachedData`. Timing is a lower-level family so diagnostics no longer cycles with Core platform headers. ContractProvider and LifeCycle form a lower-level contract family, removing the container/design-pattern cycle.

## Runtime and graphics

The first runtime targets are:

```text
sparkle_network       -> container + contract + diagnostics + base
sparkle_simulation    -> sparkle_network + sparkle_core
sparkle_platform      -> sparkle_math + sparkle_base
sparkle_gpu           -> sparkle_core + sparkle_platform + GLEW + OpenGL
sparkle_application   -> sparkle_gpu + sparkle_platform
sparkle_widget        -> sparkle_application
sparkle_engine        -> sparkle_simulation + sparkle_gpu + sparkle_widget
```

Simulation base, collision and physics currently form real cycles through value members and cross-calls. Model3D and collision also call each other, and voxel and world are mutually dependent. These groups are not split fictitiously. Further Simulation splits require a composition-root or ownership redesign and will be considered only after the Core family split is validated.

Rendering, lighting, channel and shadow-map code remains in one graphical Engine target for the same reason. `widget.cpp` stays in Application because Window depends on the base Widget. Window surfaces stay in GPU pending a GPU-only link test.

Interface umbrellas compose modules without owning implementation files:

- `sparkle_graphics` / `sparkle::graphics`: Simulation plus all graphical modules;
- `sparkle_all` / `sparkle::all`: every production module available in the configuration;
- `sparkle` / `sparkle::sparkle`: legacy graphical umbrella.

## Include and source ownership

The directory tree mirrors the target tree. Former paths are removed completely; no compatibility forwarder or duplicate header is retained. Every include in source, tests, CMake, CI and current documentation is migrated to the new path.

- `RGB`, `RGBA` and `Color` live in `type/color.hpp`.
- `RenderSnapshotContributorTrait` lives beside `RenderSnapshot` in the graphical Engine tree.
- `MeshVertexLayout::voxel()` lives in `engine/voxel/graphics.hpp` and its source. GPU no longer declares a function implemented by Engine.
- `mesh_intersection` declaration and implementation live in `simulation/collision`. `spk::Geometry` and the function signature are unchanged.
- `Light::Constants::DefaultShadowResolution` replaces the CPU lighting dependency on `ShadowMap::Constants`. The old constant remains as an alias.
- `Services` uses forward declarations for borrowed service pointers; its source includes complete types directly.
- Core-only files live in `base/`, `contract/`, `grid/`, `context/` and `timing/` when they do not belong to an existing family directory.
- Simulation sources live in `simulation/`; graphical Engine sources live in `engine/`. GPU, Application and Widget sources are being moved to their own corresponding directories as well.
- `sparkle_core.hpp` contains Core families only. `sparkle_simulation.hpp` composes Core, Network and Simulation; `sparkle_graphics.hpp` adds graphics; `sparkle.hpp` remains the generic umbrella.

## Tests

Test targets follow the same family boundaries wherever the existing tests permit it. Core becomes an aggregate of small suites such as `SparkleMathTestSuite`, `SparkleContainerTestSuite`, `SparkleDesignPatternTestSuite`, `SparkleGeometryTestSuite` and `SparkleDiagnosticsTestSuite`, rather than one monolithic executable. Header-only families still receive real behavioral tests; umbrellas receive aggregate build targets, not empty test executables.

Other module suites include `SparkleNetworkTestSuite`, `SparkleSimulationTestSuite`, `SparkleGpuTestSuite`, `SparkleApplicationTestSuite`, `SparkleWidgetTestSuite`, `SparkleEngineTestSuite` and `SparkleTestLibraryTestSuite`. Native clipboard and allocation-interception suites remain separate when they require a distinct process.

Mixed test files are assigned to the lowest target that satisfies all their link dependencies, or split by test case when that is necessary for a meaningful boundary. Coverage is not reduced to make the split pass. CTest labels preserve fast, stress, benchmark, golden and graphics selection. CI bundles, impact analysis and coverage executable lists follow the new targets.

## vcpkg packages

Each compiled or header-only family has a corresponding leaf overlay port, including `erelia-sparkle-base`, `erelia-sparkle-type`, `erelia-sparkle-contract`, `erelia-sparkle-container`, `erelia-sparkle-math`, `erelia-sparkle-grid`, `erelia-sparkle-design-pattern`, `erelia-sparkle-timing`, `erelia-sparkle-diagnostics`, `erelia-sparkle-geometry`, `erelia-sparkle-primitive3d`, `erelia-sparkle-asset`, `erelia-sparkle-system`, `erelia-sparkle-threading` and `erelia-sparkle-context`.

Runtime ports follow the same names as their CMake targets: `erelia-sparkle-network`, `erelia-sparkle-simulation`, `erelia-sparkle-gpu`, `erelia-sparkle-application`, `erelia-sparkle-widget` and `erelia-sparkle-engine`. `erelia-sparkle-test-library` remains optional.

Leaf ports build only their target and install only their component: family headers, library when present, module CMake config and copyright. They do not install aggregate headers or another family's files.

Umbrella ports compose leaf ports without duplicating them:

- `erelia-sparkle-core` composes all Core families and owns `sparkle_core.hpp` / `sparkle::core`;
- `erelia-sparkle[simulation]` adds Network and Simulation;
- `erelia-sparkle[graphics]` adds GPU, Application, Widget and Engine;
- `erelia-sparkle[all]` composes every production module and owns the generic umbrella;
- `erelia-sparkle[test-library]` adds the optional test utility and remains outside `all`.

The default Core feature replaces the old simulation terminology. All leaf and umbrella ports use the Sparkle release version rather than the stale independent `0.1.3` version. The existing Windows static support restriction is unchanged in this slice.

## Validation

- The unmodified baseline passed all 2,056 fast simulation tests with Clang.
- Configure, build and run tests with the new family targets.
- Configure and build graphical targets where the Linux environment supports them.
- Run formatting and `git diff --check` on every changed C++ file.
- Configure and install each CMake component independently to detect missing ownership or dependencies.
- Build leaf ports and consume each family alone where the environment supports vcpkg.
- Build and consume Core, Simulation, Graphics and All umbrellas, including Debug and Release in CI.
- Run complete GitHub CI on the final pushed revision and report every unrun or failed check explicitly.
