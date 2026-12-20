# Granular targets, tests and vcpkg packages

## Authorization and governing baseline

On 2026-12-20, the maintainer explicitly authorized autonomous implementation and pushes to PR #156, with review after delivery. This direct authorization is the task-specific exception to the usual per-class architecture approval gate. No matching Linear Epic or Story was found.

The approved architecture principles A1–A18 and workflow from KnowledgeBase revision `7bc7bdfbd61fb035fcc621fd9ea6c6ded681c50d` apply temporarily. The rebuilt KnowledgeBase documents marked Draft are ignored for this task. C++ changes follow the surrounding Sparkle source and the repository's pinned formatter.

## Outcome and scope

Reduce target-level coupling and make build, test and package granularity match for cohesive modules. Preserve existing C++ behavior and public CMake aliases where practical. Do not split cohesive classes merely to increase target counts.

The first implementation slice contains these compiled production modules:

| Module | CMake target | Main responsibility |
| --- | --- | --- |
| Core | `sparkle_core` | Generic utilities, containers, math, geometry, diagnostics and design patterns |
| Network | `sparkle_network` | Networking, messages, nodes and transfers |
| Engine | `sparkle_engine` | Headless ECS runtime, collision, physics, models, voxels and world |
| GPU | `sparkle_gpu` | OpenGL resources, surfaces and basic render commands |
| Application | `sparkle_application` | Application runtime, windows, events, input and base widget |
| Widget | `sparkle_widget` | UI widgets and styles |
| Engine graphics | `sparkle_engine_graphics` | Rendering, lighting, shadows, voxel graphics and EngineWidget |

Engine base, collision and physics remain in `sparkle_engine` for this slice. Their current value members and cross-calls form real cycles; separate targets now would describe a graph that the code does not satisfy. Model3D, voxel and world also remain together until their runtime dependencies are redesigned.

`SparkleTestLibrary` remains a separate optional test utility, not a production module included in `all`.

## Dependency graph

```text
sparkle_core
  └── sparkle_network
        └── sparkle_engine
              └── sparkle_engine_graphics
                    ├── sparkle_gpu
                    └── sparkle_widget
                          └── sparkle_application
                                └── sparkle_gpu
                                      └── sparkle_core
```

The actual link interfaces may expose transitive dependencies more directly. The required direction is Core below Network below headless Engine, and GPU/Application/Widget below Engine graphics. No Engine graphics sources are added to the headless `sparkle_engine` binary.

Interface umbrellas compose modules without owning implementation files:

- `sparkle_headless` / `sparkle::headless`: Core, Network and headless Engine;
- `sparkle_graphics` / `sparkle::graphics`: headless plus all graphical modules;
- `sparkle_all` / `sparkle::all`: every production module available in the configuration;
- `sparkle` / `sparkle::sparkle`: legacy graphical umbrella.

Interface umbrellas do not get empty test executables. Test aggregate targets compose the module test executables instead.

## Include and source ownership

Only verified dependency cycles are changed. Header-only value types may move to a lower-level module when that removes a real layer inversion. Rendering-specific traits and vertex-layout specializations belong beside their rendering consumers rather than in generic Core or GPU code. Public include-path moves are documented in the PR; no compatibility forwarding-header layer is introduced silently.

Sources are assigned to the target that owns their declarations and link dependencies. In particular, Network is removed from Core, and graphical Engine sources are removed from the headless Engine binary.

## Tests

Each compiled production module has a corresponding test executable:

- `SparkleCoreTestSuite`;
- `SparkleNetworkTestSuite`;
- `SparkleEngineHeadlessTestSuite`;
- `SparkleGpuTestSuite`;
- `SparkleApplicationTestSuite`;
- `SparkleWidgetTestSuite`;
- `SparkleEngineGraphicsTestSuite`.

Existing tests are partitioned by the module they exercise; coverage is not reduced to make the split pass. Shared helpers remain in the reusable test library. Aggregate targets such as `SparkleGraphicsTestSuites` preserve convenient builds, and CTest labels preserve fast, stress, benchmark, golden and graphics selection.

CI builds and restores bundles per module where practical. Impact analysis selects a changed module and its dependents. Coverage inputs and executable lists are updated with the new target names.

## vcpkg packages

Each compiled production module has a leaf overlay port:

- `erelia-sparkle-core`;
- `erelia-sparkle-network`;
- `erelia-sparkle-engine`;
- `erelia-sparkle-gpu`;
- `erelia-sparkle-application`;
- `erelia-sparkle-widget`;
- `erelia-sparkle-engine-graphics`.

`erelia-sparkle-test-library` packages the optional reusable test utility.

Leaf ports build only their CMake target and install only their component: module headers, library, module CMake config and copyright. They do not install the aggregate headers or another module's files. Module configs locate their dependencies before including their targets file.

The existing `erelia-sparkle` port becomes the feature umbrella:

- `headless` composes Core, Network and Engine and owns the headless aggregate header/target;
- `graphics` composes headless, GPU, Application, Widget and Engine graphics and owns the graphics aggregate header/target;
- `all` composes every production module and owns the generic aggregate header/targets;
- `test-library` adds the optional test utility and remains outside `all`.

The default remains headless for compatibility. Consumers requesting everything select `erelia-sparkle[all]`. Umbrella packages contain no duplicate leaf libraries or headers.

All leaf and umbrella ports use the Sparkle release version rather than the stale independent `0.1.3` port version. The existing Windows static support restriction is unchanged in this slice.

## Validation

- Configure, build and run headless tests locally with Clang.
- Configure and build graphical targets where the Linux environment supports them.
- Run formatting and `git diff --check` on every changed C++ file.
- Configure and install each CMake component independently to detect missing ownership or dependencies.
- Build leaf ports and consume each module alone where the environment supports vcpkg.
- Build and consume headless, graphics and all umbrellas, including Debug and Release in CI.
- Run the complete GitHub CI on the final pushed revision and report any unrun or failed check explicitly.
