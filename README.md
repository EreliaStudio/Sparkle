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

- `SPARKLE_BUILD_GRAPHICS` (default `ON`) builds the graphical layers: GPU, application, widget and graphical engine. Set it to `OFF` for a headless Core + Simulation build.
- `SPARKLE_BUILD_TEST_LIBRARY` (default `OFF`) installs reusable test utilities.
- `BUILD_TESTING` (default `OFF`) builds the unit test suites.

The default install prefix is `install/<preset>` (`install/release` for the preset above).

### Tests

```powershell
cmake --workflow --preset testRelease
```

Use `testDebug` for a Debug build with tests enabled. Both workflows configure with `BUILD_TESTING=ON` and the root manifest's `tests` feature, build, and run the suites.

## Using Sparkle

Consume the installed CMake package:

```cmake
find_package(sparkle CONFIG REQUIRED)

target_link_libraries(my_target
    PRIVATE
        sparkle::engine   # graphical build; use sparkle::simulation for a headless build
)
```

Main targets:

- `sparkle::core` - interface umbrella for the Core family targets (`base`, `type`, `contract`, `container`, `math`, `runtime`, `design_pattern`, `geometry`, `primitive3d`, `asset`, `system`, `threading`).
- `sparkle::simulation` - ECS runtime, collision, physics, models, voxels and world without graphics.
- `sparkle::engine` - graphical engine built on Simulation, with rendering, lighting, shadows, voxel rendering and `EngineWidget` when graphics is enabled.
- `sparkle::gpu` - OpenGL/GPU resources, surfaces and base render commands.
- `sparkle::application` - application runtimes, windows, events, input and the base `Widget` class.
- `sparkle::widget` - UI widgets, default style and embedded widget resources.
- `sparkle::graphics` - complete graphical module graph.
- `sparkle::all` - every available production module.
- `sparkle::sparkle` - legacy target available in a graphics-enabled installation.

`find_package(sparkle CONFIG REQUIRED COMPONENTS Core Engine)` limits the requested package components. Use `COMPONENTS Core Graphics` for a graphical installation or `COMPONENTS All` for every available layer.

Public umbrella headers follow the package layers: `sparkle_core.hpp` (Core), `sparkle_simulation.hpp` (Core, Network and Simulation), `sparkle_graphics.hpp` (graphics) and `sparkle.hpp` (graphical package). The extensionless headers `sparkle`, `sparkle_core`, `sparkle_simulation` and `sparkle_graphics` are compatibility forwarding headers for their `.hpp` counterparts.

Graphical installations also provide embedded widget and shader resources through `<spk_widget_resources.hpp>` and `<spk_gpu_resources.hpp>`.

### TestLibrary

Enable `SPARKLE_BUILD_TEST_LIBRARY` when building from source, or the `test-library` vcpkg feature, to install reusable test utilities:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS Core Graphics TestLibrary)
target_link_libraries(my_tests PRIVATE Sparkle::TestLibrary)
```

The TestLibrary does not require GoogleTest. Its OpenGL capture utilities require Windows/WGL.

## vcpkg

The vcpkg port name is `erelia-sparkle`. It is staged in this repository as an overlay port at `ports/erelia-sparkle` while preparation for submission to the official vcpkg registry is completed.

Features:

- default (no features) - headless Core + Simulation package.
- `graphics` - adds GPU, application, widget and graphical engine layers.
- `test-library` - adds the reusable test utilities and implies `graphics`.

### Published packages on the VPS

Validated CI runs on `v0.1.6` publish the vcpkg binary-cache entries and exported packages to the Sparkle VPS:

- Binary cache: `http://217.182.162.137/vcpkg/`
- Exported packages: `http://217.182.162.137/vcpkg/exports/`
- Latest validated artifacts: `http://217.182.162.137/latest/`

### Using the port with vcpkg and the VPS cache

1. Declare the dependency in your project's `vcpkg.json`:

```json
{
  "dependencies": [
    {
      "name": "erelia-sparkle",
      "default-features": false,
      "features": ["graphics"]
    }
  ]
}
```

2. Point vcpkg at the overlay port in your Sparkle checkout from `vcpkg-configuration.json`:

```json
{
  "overlay-ports": ["../Sparkle/ports"]
}
```

Adjust the relative path to your checkout, or pass `--overlay-ports=<path-to-Sparkle>/ports` on the vcpkg command line. The port definition is still needed locally; the VPS is the binary package source.

3. Configure vcpkg to read the VPS binary cache before installing (PowerShell):

```powershell
$env:VCPKG_BINARY_SOURCES = 'clear;http,http://217.182.162.137/vcpkg/{sha}.zip,read'
```

vcpkg then restores matching packages from `http://217.182.162.137/vcpkg/{sha}.zip` instead of rebuilding them. Standalone exported archives are also available at `http://217.182.162.137/vcpkg/exports/` (`erelia-sparkle-debug.zip`, `erelia-sparkle-release.zip`, and their `-graphics` variants).

4. Use the package through the normal CMake interface:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS Core Graphics)
target_link_libraries(my_target PRIVATE sparkle::engine)
```

### Prebuilt Windows packages

Revision-pinned prebuilt Windows packages are published on revision-specific GitHub Releases named `sparkle-v<version>-g<full-commit>`, together with a matching `.sha256` file. They are separate from the `erelia-sparkle` vcpkg port.

## License

Sparkle's own source is distributed under the [MIT License](LICENSE). The bundled Liberation Sans font is distributed under the SIL Open Font License 1.1; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `resources/fonts/LICENSE-Liberation.txt`.
