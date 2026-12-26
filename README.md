# Sparkle

Sparkle is a C++23 static library for building graphical applications with a focus on UI, rendering, resources and application runtime infrastructure. Supported targets are x64 desktop Windows and Linux/X11 with OpenGL.

## Requirements

- C++23 compiler (clang-cl/MSVC on Windows, GCC on Linux)
- CMake 3.25 or newer
- Ninja
- vcpkg, available through the `VCPKG_ROOT` environment variable
- OpenGL, GLEW, stb and X11 development libraries (Linux) for graphical builds

## Building from source

Sparkle uses CMake presets and the vcpkg manifest at the repository root. With `VCPKG_ROOT` set:

```powershell
cmake --preset release -DCMAKE_CXX_COMPILER=clang-cl
cmake --build --preset release
cmake --install build/release
```

Build options:

- `SPARKLE_BUILD_GRAPHICS` (default `ON`) builds the graphical layers: GPU, application, UI and graphical engine. Set it to `OFF` for a headless `sparkle::no-gpu` build.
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
find_package(sparkle CONFIG REQUIRED COMPONENTS core engine)

target_link_libraries(my_target
    PRIVATE
        sparkle::engine   # graphical build; use sparkle::no-gpu for a headless build
)
```

Linkable targets:

- Core: `sparkle::core::base`, `sparkle::core::container`, `sparkle::core::math`, `sparkle::core::runtime`, `sparkle::core::patterns`, `sparkle::core::geometry`, `sparkle::core::threading`, `sparkle::core::asset`, `sparkle::core::cli`.
- Kernel: `sparkle::kernel::window`, `sparkle::kernel::event`, `sparkle::kernel::opengl`, `sparkle::kernel::clipboard`, `sparkle::kernel::network`.
- GPU: `sparkle::gpu::opengl`, `sparkle::gpu::resources`, `sparkle::gpu::rendering`.
- Application: `sparkle::application::runtime`, `sparkle::application::window`, `sparkle::application::event`, `sparkle::application::input`, `sparkle::application::widget`, `sparkle::application::clipboard`.
- Engine: `sparkle::engine::ecs`, `sparkle::engine::ecs2d`, `sparkle::engine::ecs3d`, `sparkle::engine::runtime`, `sparkle::engine::collision`, `sparkle::engine::physics`, `sparkle::engine::light`, `sparkle::engine::lighting`, `sparkle::engine::shadow`, `sparkle::engine::model3d`, `sparkle::engine::voxel`, `sparkle::engine::world`, `sparkle::engine::network`, `sparkle::engine::backend`, `sparkle::engine::rendering`, `sparkle::engine::engine_runtime`, `sparkle::engine::engine_widget`.
- UI: `sparkle::ui::widget`, `sparkle::ui::layout`, `sparkle::ui::view`, `sparkle::ui::style`.
- Umbrellas: `sparkle::core`, `sparkle::kernel`, `sparkle::gpu`, `sparkle::application`, `sparkle::engine`, `sparkle::ui`, `sparkle::no-gpu`, `sparkle::graphics`, `sparkle::all`.

`find_package(sparkle CONFIG REQUIRED COMPONENTS ...)` accepts layer names (`core`, `kernel`, `gpu`, `application`, `engine`, `ui`, `graphics`, `all`, `no_gpu`), module targets (`core::base`, `kernel::network`, `engine::rendering`, etc.) and unique module short names (`network`, `base`, etc.). Legacy capitalized component names (`Core`, `Graphics`, `TestLibrary`) remain supported.

Public umbrella headers: `sparkle_core.hpp`, `sparkle_simulation.hpp`, `sparkle_no_gpu.hpp`, `sparkle_graphics.hpp`, `sparkle.hpp`.

### TestLibrary

Enable `SPARKLE_BUILD_TEST_LIBRARY` when building from source, or the `test-library` vcpkg feature, to install reusable test utilities:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS core graphics TestLibrary)
target_link_libraries(my_tests PRIVATE Sparkle::TestLibrary)
```

The TestLibrary does not require GoogleTest. Its OpenGL capture utilities require a graphical Windows/WGL or Linux/X11/GLX context.

## vcpkg

The vcpkg port name is `erelia-sparkle`. It is published in the Erelia Studio enterprise Git registry hosted at `https://github.com/EreliaStudio/vcpkg-registry.git`. The port exposes the `graphics` and `test-library` features.

### Registry configuration

Declare the dependency in `vcpkg.json`:

```json
{
  "dependencies": [
    {
      "name": "erelia-sparkle",
      "features": ["graphics"]
    }
  ]
}
```

Configure the enterprise registry in `vcpkg-configuration.json`:

```json
{
  "default-registry": {
    "kind": "builtin",
    "baseline": "0c2a9ace1964b818b15f7ae50ba1c42404918a7b"
  },
  "registries": [
    {
      "kind": "git",
      "repository": "https://github.com/EreliaStudio/vcpkg-registry.git",
      "baseline": "<registry-commit-sha>",
      "packages": ["erelia-*"]
    }
  ]
}
```

Use the current registry HEAD as `<registry-commit-sha>`:

```powershell
git ls-remote https://github.com/EreliaStudio/vcpkg-registry.git HEAD
```

Or pin any previously published registry commit.

### Precompiled packages

Validated changes merged to `main` publish the port and its precompiled binary cache both to the public VPS HTTP cache and to GitHub Packages NuGet.

For public, unauthenticated consumption:

```powershell
$env:VCPKG_BINARY_SOURCES = 'clear;http,https://erelia-studio.com/vcpkg/{sha}.zip,read'
vcpkg install
```

For authenticated enterprise consumption through GitHub Packages:

```powershell
$env:VCPKG_BINARY_SOURCES = 'clear;nuget,https://nuget.pkg.github.com/EreliaStudio/index.json,read'
vcpkg install
```

The GitHub Packages NuGet feed requires authentication with a GitHub token that has `read:packages` access, even for public packages; configure it as a NuGet source for vcpkg. The public HTTP cache requires no authentication. When the package ABI matches a published cache entry, vcpkg restores the precompiled libraries and headers without compiling Sparkle. On a cache miss or unsupported ABI, vcpkg builds Sparkle from the published source port.

Supported configurations:

- Windows x64 static (`x64-windows-static`): default (Core + Simulation), `graphics`, `test-library`.
- Linux x64 (`x64-linux`): default (Core + Simulation), `graphics`, `test-library`.

Use the installed package through the normal CMake interface:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS core graphics kernel::network)
target_link_libraries(my_target PRIVATE sparkle::engine sparkle::kernel::network)
```

## License

Sparkle's own source is distributed under the [MIT License](LICENSE). The bundled Liberation Sans font is distributed under the SIL Open Font License 1.1; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `resources/fonts/LICENSE-Liberation.txt`.
