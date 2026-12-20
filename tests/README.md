# Sparkle unit tests

The unit tests are split along the same boundary as the installed libraries.

- `Core` builds `SparkleCoreTestSuite` and mirrors generic Core and headless Engine production folders inside `Core/Unit`, `Core/Integration`, `Core/Stress` and `Core/MemorySafety`.
  It links `sparkle::core`, `sparkle::engine` and GoogleTest and is expected to run on Windows and Linux.
- `Graphics` builds layer test suites under `Graphics/Unit`, `Graphics/Integration`, `Graphics/Golden`, `Graphics/Performance` and `Graphics/Native`:
  - `SparkleApplicationTestSuite` links `sparkle::application`
  - `SparkleGpuTestSuite` links `sparkle::gpu` and `sparkle::application`
  - `SparkleWidgetTestSuite` links `sparkle::widget`
  - `SparkleEngineTestSuite` links `sparkle::engine`
  - `SparkleClipboardTestSuite` links `sparkle::application`
  - all graphical suites use `Sparkle::TestLibrary` and GoogleTest; `SparkleGraphicsTestSuites` is the aggregate build target.
- On Windows, the native clipboard integration tests are extracted into
  `SparkleClipboardTestSuite`. Its custom main switches the process to a private window station
  and desktop before GoogleTest starts, so the tests use a real Win32 clipboard without reading,
  replacing, or restoring the interactive user's clipboard. Open-failure behavior is injected
  deterministically through a test-only internal clipboard hook instead of process contention.
- `SparkleTestLibrary` remains the reusable graphical test-support package and links `sparkle::application`.

Graphical fixtures, golden images, fonts and texture resources live under `Graphics/resources`.
The Win32 clipboard test runner lives under `Graphics/helpers`. The `TextEdit` unit tests use
an injected in-memory clipboard backend and never depend on Win32. Core tests deliberately have
no dependency on those files.

Both source trees are discovered recursively within their validation categories. Place new tests in the appropriate category and subsystem, put shared fixtures in `helpers`, and update the case-level CTest labels when special routing is required. Mixed-category fixtures may remain together to avoid duplicating setup and helpers. External consumer fixtures live in `Packaging/CoreConsumer`, `Packaging/GraphicsConsumer` and `Packaging/TestLibraryConsumer`.

The [CI workflow](../.github/workflows/ci.yml) defines test selection and shared build artifacts.

The regular test presets build and execute both suites on Windows:

```powershell
cmake --workflow --preset testDebug
cmake --workflow --preset testRelease
```

CI splits work into Static Analysis, Build, Test, Coverage and Packaging stages. An impact analysis job selects Core and/or Graphics validation from the changed paths; Release test bundles are built with and without graphics; tests run only in Release and publish the LLVM coverage profiles consumed by the Coverage stage; once coverage succeeds, vcpkg packages (Debug and Release libraries, headless and graphics) are built and exported; and the validated coverage report plus vcpkg packages are published to the VPS only after coverage succeeds on `v0.1.6`. See [CI pipeline and VPS hosting](../docs/ci-vps-hosting.md).

Reusable graphical helpers remain available through:

```cpp
#include "sparkle_test.hpp"
```

Golden-image output is written beneath the Graphics build directory. CI never accepts or regenerates
reference images automatically.
