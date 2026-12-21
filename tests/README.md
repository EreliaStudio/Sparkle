# Sparkle unit tests

Test executables follow the production family boundaries. Aggregate targets build groups of suites without introducing empty tests for interface umbrellas.

## Core families

`SparkleCoreTestSuites` builds the Core family suites:

- `SparkleBaseTestSuite`;
- `SparkleTypeTestSuite`;
- `SparkleContractTestSuite`;
- `SparkleContainerTestSuite`;
- `SparkleMathTestSuite`;
- `SparkleDesignPatternTestSuite`;
- `SparkleRuntimeTestSuite`;
- `SparkleGeometryTestSuite`;
- `SparklePrimitive3DTestSuite`;
- `SparkleAssetTestSuite`;
- `SparkleSystemTestSuite`;
- `SparkleThreadingTestSuite`;

Their sources live under the matching directories in `Core/Unit`, `Core/Stress` and `Core/Performance` and are listed explicitly per suite in `Core/CMakeLists.txt`. Each suite links its production family directly.

## Network and Simulation

- `SparkleNetworkTestSuite` links `sparkle::network` and covers `Core/Unit/network` and `Core/Integration/network`.
- `SparkleSimulationCoreTestSuite` links `sparkle::simulation_core` and `sparkle::simulation_runtime` and covers ECS entities, attachments, queries, registries, system uniqueness and service tests.
- `SparkleSimulation2DTestSuite` links `sparkle::simulation2d`;
- `SparkleSimulation3DTestSuite` links `sparkle::simulation3d`, `sparkle::simulation2d` and `sparkle::simulation_runtime` and covers typed 3D entities, publishable entities and hierarchy integration;
- `SparkleModel3DTestSuite` links `sparkle::model3d`;
- `SparkleLightTestSuite` links `sparkle::light` and `sparkle::simulation_runtime`;
- `SparkleCollisionTestSuite` links `sparkle::collision`, `sparkle::voxel` and `sparkle::simulation_runtime`;
- `SparklePhysicsTestSuite` links `sparkle::physics`, `sparkle::world` and `sparkle::simulation_runtime`;
- `SparkleVoxelTestSuite` links `sparkle::voxel`;
- `SparkleWorldTestSuite` links `sparkle::world` and `sparkle::simulation_runtime`;
- `SparkleSimulationRuntimeTestSuite` links `sparkle::simulation_runtime` and covers runtime construction, update and service isolation;
- `SparkleBVHMemoryBenchmark` remains a separate process because allocation interception must not affect other tests.

Suites that construct `Simulation` link the `sparkle::simulation_runtime` leaf because the runtime owns its constructor and service wiring. No simulation suite links the `sparkle::simulation` umbrella. `SparkleNetworkTestSuites` and `SparkleSimulationTestSuites` are aggregate build targets; the Simulation aggregate includes the Core and Network aggregates, every Simulation module suite and the BVH benchmark.

Mixed test files are assigned to the lowest suite that satisfies all their link dependencies. This preserves coverage without reintroducing a monolithic executable. Add new test sources to the explicit suite source list in `Core/CMakeLists.txt`.

## Graphics

`SparkleGraphicsTestSuites` builds layer test suites under `Graphics/Unit`, `Graphics/Integration`, `Graphics/Golden`, `Graphics/Performance` and `Graphics/Native`:

- `SparkleApplicationTestSuite` links `sparkle::application`;
- `SparkleTestLibraryTestSuite` covers the reusable test utility;
- `SparkleGpuTestSuite` links `sparkle::gpu` and `sparkle::application`;
- `SparkleWidgetTestSuite` links `sparkle::widget`;
- `SparkleEngineLightingTestSuite` links `sparkle::engine_lighting` and `sparkle::engine_runtime`;
- `SparkleEngineShadowMapTestSuite` links `sparkle::engine_shadow_map` and `sparkle::simulation_runtime`;
- `SparkleRenderingTestSuite` links `sparkle::rendering` and `sparkle::engine_runtime`;
- `SparkleModel3DRenderingTestSuite` links `sparkle::model3d_rendering`, `sparkle::voxel_rendering`, `sparkle::collision` and `sparkle::engine_widget`;
- `SparkleVoxelRenderingTestSuite` links `sparkle::voxel_rendering` and `sparkle::engine_widget`;
- `SparkleEngineRuntimeTestSuite` links `sparkle::engine_runtime`, `sparkle::widget`, `sparkle::physics` and `sparkle::world`;
- `SparkleEngineWidgetTestSuite` links `sparkle::engine_widget`;
- `SparkleClipboardTestSuite` links `sparkle::application` on Windows.

No graphics suite links the `sparkle::engine` umbrella. `Graphics/CMakeLists.txt` lists each suite's sources explicitly.

All graphical suites use `Sparkle::TestLibrary` and GoogleTest. On Windows, native clipboard integration tests use a private window station and desktop before GoogleTest starts, so they never read, replace or restore the interactive user's clipboard. Open-failure behavior is injected deterministically through a test-only internal clipboard hook.

`SparkleTestLibrary` remains the reusable graphical test-support package and links `sparkle::application`.

## Resources and discovery

Graphical fixtures, golden images, fonts and texture resources live under `Graphics/resources`. The Win32 clipboard test runner lives under `Graphics/helpers`. `TextEdit` unit tests use an injected in-memory clipboard backend and never depend on Win32. Core tests deliberately have no dependency on those files.

Place new tests in the appropriate family and category, add them to the owning suite's explicit source list, put shared fixtures in `helpers`, and update case-level CTest labels when special routing is required. Mixed-category fixtures may remain together to avoid duplicating setup and helpers. External consumer fixtures live in `Packaging/CoreConsumer`, `Packaging/GraphicsConsumer` and `Packaging/TestLibraryConsumer`.

`PublicHeaders/CMakeLists.txt` builds `SparklePublicHeaderChecks`, which compiles every public header in its own translation unit so each header must include its own dependencies. The target is attached to the test-suite aggregates and applies the selected graphics configuration.

`python tools/ci/check_layer_includes.py` validates that public headers and sources only include headers from their declared CMake target dependency closure, checks umbrella coverage and keeps the per-header compile list in sync. It runs in the Linux static-analysis CI job and can be invoked directly from a checkout.

The [CI workflow](../.github/workflows/ci.yml) defines the parallel layer test jobs and shared build artifacts.

The regular test presets build and execute the suites on Windows:

```powershell
cmake --workflow --preset testDebug
cmake --workflow --preset testRelease
```

CI splits work into Static Analysis, Build, Test, Coverage and Packaging stages. Release test bundles contain the family executables and their CTest registrations. Tests run only in Release, one parallel job per layer, and publish LLVM coverage profiles consumed by the Coverage stage. Validated artifacts and vcpkg packages are published to the VPS only after coverage succeeds on `v0.1.6`. See [CI pipeline and VPS hosting](../docs/ci-vps-hosting.md).

Reusable graphical helpers remain available through:

```cpp
#include "sparkle_test.hpp"
```

Golden-image output is written beneath the Graphics build directory. CI never accepts or regenerates reference images automatically.
