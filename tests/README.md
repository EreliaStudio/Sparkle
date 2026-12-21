# Sparkle unit tests

Test executables follow the production family boundaries. Aggregate targets build groups of suites without introducing empty tests for interface umbrellas.

## Core families

`SparkleCoreTestSuites` builds the Core family suites:

- `SparkleBaseTestSuite`;
- `SparkleTypeTestSuite`;
- `SparkleContractTestSuite`;
- `SparkleContainerTestSuite`;
- `SparkleMathTestSuite`;
- `SparkleGridTestSuite`;
- `SparkleDesignPatternTestSuite`;
- `SparkleTimingTestSuite`;
- `SparkleDiagnosticsTestSuite`;
- `SparkleGeometryTestSuite`;
- `SparklePrimitive3DTestSuite`;
- `SparkleAssetTestSuite`;
- `SparkleSystemTestSuite`;
- `SparkleThreadingTestSuite`;
- `SparkleContextTestSuite`.

Their sources live under the matching directories in `Core/Unit`, `Core/Stress` and `Core/Performance`. Each suite links its production family directly. `Core/CMakeLists.txt` fails configuration if an existing test is unassigned or assigned to multiple families.

## Network and Simulation

- `SparkleNetworkTestSuite` links `sparkle::network` and covers `Core/Unit/network` and `Core/Integration/network`.
- `SparkleSimulationTestSuite` links `sparkle::simulation` and covers ECS, collision, physics, Model3D, voxel and world tests under `Core/Unit/simulation` and `Core/Integration/simulation`.
- `SparkleBVHMemoryBenchmark` remains a separate process because allocation interception must not affect other tests.
- `SparkleNetworkTestSuites` and `SparkleSimulationTestSuites` are aggregate build targets. The Simulation aggregate includes the Core and Network aggregates, Simulation and the BVH benchmark.

Mixed test files are assigned to the lowest suite that satisfies all their link dependencies. This preserves coverage without reintroducing a monolithic executable.

## Graphics

`SparkleGraphicsTestSuites` builds layer test suites under `Graphics/Unit`, `Graphics/Integration`, `Graphics/Golden`, `Graphics/Performance` and `Graphics/Native`:

- `SparkleApplicationTestSuite` links `sparkle::application`;
- `SparkleTestLibraryTestSuite` covers the reusable test utility;
- `SparkleGpuTestSuite` links `sparkle::gpu` and `sparkle::application`;
- `SparkleWidgetTestSuite` links `sparkle::widget`;
- `SparkleEngineTestSuite` links `sparkle::engine`;
- `SparkleClipboardTestSuite` links `sparkle::application` on Windows.

All graphical suites use `Sparkle::TestLibrary` and GoogleTest. On Windows, native clipboard integration tests use a private window station and desktop before GoogleTest starts, so they never read, replace or restore the interactive user's clipboard. Open-failure behavior is injected deterministically through a test-only internal clipboard hook.

`SparkleTestLibrary` remains the reusable graphical test-support package and links `sparkle::application`.

## Resources and discovery

Graphical fixtures, golden images, fonts and texture resources live under `Graphics/resources`. The Win32 clipboard test runner lives under `Graphics/helpers`. `TextEdit` unit tests use an injected in-memory clipboard backend and never depend on Win32. Core tests deliberately have no dependency on those files.

Source trees are discovered recursively within their validation categories. Place new tests in the appropriate family and category, put shared fixtures in `helpers`, and update case-level CTest labels when special routing is required. Mixed-category fixtures may remain together to avoid duplicating setup and helpers. External consumer fixtures live in `Packaging/CoreConsumer`, `Packaging/GraphicsConsumer` and `Packaging/TestLibraryConsumer`.

The [CI workflow](../.github/workflows/ci.yml) defines test selection and shared build artifacts.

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
