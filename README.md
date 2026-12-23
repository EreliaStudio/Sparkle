# Sparkle

Sparkle is a C++23 static library for building graphical applications with a focus on UI, rendering, resources and application runtime infrastructure. The validated target is x64 desktop Windows with OpenGL.

## Requirements

- C++23 compiler (validated with clang-cl using the MSVC ABI)
- CMake 3.25 or newer
- Ninja
- vcpkg, available through the `VCPKG_ROOT` environment variable
- OpenGL, GLEW and stb for graphical builds

## Building from source

Sparkle uses CMake presets and the vcpkg manifest at the repository root. With `VCPKG_ROOT` set:

```powershell
cmake --preset release -DCMAKE_CXX_COMPILER=clang-cl
cmake --build --preset release
cmake --install build/release
```

Build options:

- `SPARKLE_BUILD_GRAPHICS` (default `ON`) builds the GPU, application, UI and graphical engine layers alongside the headless subset. Set it to `OFF` for a headless `sparkle::no-gpu` build.
- `SPARKLE_BUILD_TEST_LIBRARY` (default `OFF`) installs reusable test utilities.
- `BUILD_TESTING` (default `OFF`) builds the unit test suites.

The default install prefix is `install/<preset>` (`install/release` for the preset above).

### Tests

```powershell
cmake --workflow --preset testRelease
```

Use `testDebug` for a Debug build with tests enabled. Both workflows configure with `BUILD_TESTING=ON` and the root manifest's `tests` feature, build, and run the suites.

Tests are built as one executable per module (`sparkle_tests_<layer>_<module>`). Each test also gets a module label (`module-core-base`, `module-engine-rendering`, ...) and a layer label (`layer-core`, `layer-engine`, `layer-gpu`, ...). Layer aggregate targets (`SparkleCoreTests`, `SparkleKernelTests`, `SparkleGpuTests`, `SparkleApplicationTests`, `SparkleEngineTests`, `SparkleUiTests`, `SparkleSupportTests`) build their module executables, and `SparkleAllTests` builds every layer.

Run one module, one layer, or the full suite:

```powershell
ctest --test-dir build/testRelease -j8 -L "^module-core-base$" -LE "^(Benchmark|Performance)$"
ctest --test-dir build/testRelease -j8 -L "^layer-engine$" -LE "^(Benchmark|Performance)$"
ctest --test-dir build/testRelease -j8 -LE "^(Benchmark|Performance)$"
```

The CI test job builds `SparkleAllTests` and runs the complete suite with `ctest -j8`.

## Using Sparkle

Consume the installed CMake package:

```cmake
find_package(sparkle CONFIG REQUIRED)

target_link_libraries(my_target
    PRIVATE
        sparkle::engine   # graphical build; use sparkle::simulation for a headless build
)
```

Layer and module targets use the `sparkle::<layer>::<module>` naming pattern:

- Core: `sparkle::core::base`, `sparkle::core::container`, `sparkle::core::math`, `sparkle::core::runtime`, `sparkle::core::patterns`, `sparkle::core::geometry`, `sparkle::core::threading`, `sparkle::core::asset`, `sparkle::core::cli`.
- Kernel: `sparkle::kernel::window`, `sparkle::kernel::event`, `sparkle::kernel::opengl`, `sparkle::kernel::clipboard`, `sparkle::kernel::network`.
- GPU: `sparkle::gpu::opengl`, `sparkle::gpu::resources`, `sparkle::gpu::rendering`.
- Application: `sparkle::application::runtime`, `sparkle::application::window`, `sparkle::application::event`, `sparkle::application::input`, `sparkle::application::widget`, `sparkle::application::clipboard`.
- Engine: `sparkle::engine::ecs`, `sparkle::engine::ecs2d`, `sparkle::engine::ecs3d`, `sparkle::engine::runtime`, `sparkle::engine::collision`, `sparkle::engine::physics`, `sparkle::engine::light`, `sparkle::engine::lighting`, `sparkle::engine::shadow`, `sparkle::engine::model3d`, `sparkle::engine::voxel`, `sparkle::engine::world`, `sparkle::engine::network`, `sparkle::engine::backend`, `sparkle::engine::rendering`, `sparkle::engine::engine_runtime`, `sparkle::engine::engine_widget`.
- UI: `sparkle::ui::widget`, `sparkle::ui::layout`, `sparkle::ui::view`, `sparkle::ui::style`.

Layer umbrellas and package entry points:

- `sparkle::core`, `sparkle::kernel`, `sparkle::gpu`, `sparkle::application`, `sparkle::engine`, `sparkle::ui` — each layer's complete module set.
- `sparkle::no-gpu` — complete headless subset (`sparkle::no-gpu` is also available as `sparkle::no_gpu`).
- `sparkle::simulation` — legacy headless umbrella.
- `sparkle::widget` — legacy UI umbrella.
- `sparkle::graphics` — complete graphical module graph.
- `sparkle::all` — every available production module.
- `sparkle::sparkle` — complete graphical library target when graphics is enabled.

`find_package(sparkle CONFIG REQUIRED COMPONENTS Core Engine)` limits the requested package components. Use `COMPONENTS Core Graphics` for a graphical installation or `COMPONENTS All` for every available layer.

Public umbrella headers follow the package layers: `sparkle_core.hpp` (Core), `sparkle_simulation.hpp` (Core, Network and headless Engine), `sparkle_no_gpu.hpp` (headless subset), `sparkle_graphics.hpp` (graphics) and `sparkle.hpp` (graphical package). The extensionless headers are compatibility forwarding headers for their `.hpp` counterparts.

Graphical installations also provide embedded widget and shader resources through `<spk_widget_resources.hpp>` and `<spk_gpu_resources.hpp>`.

### TestLibrary

Enable `SPARKLE_BUILD_TEST_LIBRARY` when building from source, or the `test-library` vcpkg feature, to install reusable test utilities:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS Core Graphics TestLibrary)
target_link_libraries(my_tests PRIVATE Sparkle::TestLibrary)
```

The TestLibrary does not require GoogleTest. Its OpenGL capture utilities require Windows/WGL.

## vcpkg

The vcpkg port name is `erelia-sparkle`. It is published in the Sparkle Git registry hosted at `https://erelia-studio.com/vcpkg-registry.git`. No overlay or local Sparkle checkout is required.

### Registry configuration

Declare the dependency in `vcpkg.json`:

```json
{
  "dependencies": [
    {
      "name": "erelia-sparkle",
      "features": ["windows"]
    }
  ]
}
```

Configure the registry in `vcpkg-configuration.json`:

```json
{
  "default-registry": {
    "kind": "builtin",
    "baseline": "<vcpkg-builtin-baseline>"
  },
  "registries": [
    {
      "kind": "git",
      "repository": "https://erelia-studio.com/vcpkg-registry.git",
      "baseline": "<registry-commit-sha>",
      "packages": ["erelia-sparkle"]
    }
  ]
}
```

`default-registry` is required by vcpkg whenever a custom registry is configured. Set its `baseline` to the builtin vcpkg baseline of your vcpkg checkout (`git -C <vcpkg-root> rev-parse HEAD`). Use the current Sparkle registry HEAD as `<registry-commit-sha>`:

```powershell
git ls-remote https://erelia-studio.com/vcpkg-registry.git HEAD
```

Or pin any previously published registry commit.

### Precompiled packages

Validated CI runs on `v0.1.6` build and publish the precompiled packages and binary-cache entries to the VPS under `https://erelia-studio.com/vcpkg/`.

Configure vcpkg to read the VPS binary cache (PowerShell), then install:

```powershell
$env:VCPKG_BINARY_SOURCES = 'default,readwrite;http,https://erelia-studio.com/vcpkg/{sha}.zip,read'
vcpkg install
```

When the package ABI matches a published cache entry, vcpkg restores the precompiled libraries and headers without compiling Sparkle. On a cache miss or unsupported ABI, vcpkg builds Sparkle from the published source port.

Supported configurations:

- Windows x64 static (`x64-windows-static`): default (Core + Simulation), `windows`, `test-library`.
- Linux x64 (`x64-linux`): default (Core + Simulation). `windows` and `test-library` are Windows-only for now.

Use the installed package through the normal CMake interface:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS Core Graphics)
target_link_libraries(my_target PRIVATE sparkle::engine)
```

## License

Sparkle's own source is distributed under the [MIT License](LICENSE). The bundled Liberation Sans font is distributed under the SIL Open Font License 1.1; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `resources/fonts/LICENSE-Liberation.txt`.
