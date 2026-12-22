# Sparkle

Sparkle is a C++23 static library for building graphical applications with a focus on UI, rendering, resources, and application runtime infrastructure.

The current public release line is validated for x64 desktop Windows and uses OpenGL. Sparkle is developed in `EreliaStudio/Sparkle`. Sparkle's own source is licensed under the MIT License; bundled third-party material retains its own license.

## Requirements

- C++23 compiler
- CMake 3.25 or newer
- Windows desktop
- OpenGL
- GLEW
- stb

The project is currently developed and validated with clang-cl using the MSVC ABI.

## CMake package

Sparkle installs a standard CMake package with one target per family:

- `sparkle::core` — interface umbrella for the `base`, `type`, `contract`, `container`, `math`, `grid`, `design_pattern`, `timing`, `diagnostics`, `geometry`, `primitive3d`, `asset`, `system`, `threading` and `context` families
- `sparkle::network` — networking, messages, nodes and transfers
- `sparkle::simulation` — ECS runtime, collision, physics, models, voxels and world without graphics
- `sparkle::platform` — native window and message-queue primitives shared by GPU and Application
- `sparkle::gpu` — OpenGL/GPU resources, `WindowSurface` and base render infrastructure
- `sparkle::application` — application runtimes, windows, events, input and the base `Widget` class
- `sparkle::widget` — UI widgets, custom default style and embedded widget resources, excluding `EngineWidget`
- `sparkle::engine` — graphical engine derived from Simulation, with rendering, lighting, shadows, voxel rendering and `EngineWidget` when graphics is enabled

Each family links only the lower families it uses. `sparkle::core` is an interface umbrella, not a monolithic library. Use `sparkle::graphics` for the complete graphical module graph, `sparkle::all` for every available production module, or the legacy `sparkle::sparkle` target in a graphics-enabled installation.

```cmake
find_package(sparkle CONFIG REQUIRED)

target_link_libraries(my_target
    PRIVATE
        sparkle::engine
)
```

Consumers should use the installed package rather than add Sparkle's source tree as a subdirectory.

Public umbrella headers follow the package layers: `sparkle_core.hpp` covers the Core families, `sparkle_simulation.hpp` adds networking and simulation, `sparkle_graphics.hpp` adds platform, GPU, application, widget and graphical engine headers, and `sparkle.hpp` includes the graphical package. The extensionless headers `sparkle`, `sparkle_core`, `sparkle_graphics` and `sparkle_simulation` are compatibility forwarding headers for their `.hpp` counterparts. See [public header migrations](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Projects/Sparkle/Docs/public-header-migrations.md) for the v0.1.6 header moves.

## Embedded resources

Graphical installations expose Sparkle's embedded resources to consumers through the generated `spk_widget_resources.hpp` and `spk_gpu_resources.hpp` headers:

```cpp
#include <spk_gpu_resources.hpp>
#include <spk_widget_resources.hpp>

auto iconBytes = spk::resources::widget::get("textures/default_iconset.png");
bool hasFont = spk::resources::widget::contains("fonts/liberation_sans_regular.ttf");
auto example = spk::resources::widget::text("examples/hello.txt");
auto shader = spk::resources::gpu::text("shaders/draw_color_mesh.vert.glsl");
```

`get` returns `std::span<const std::uint8_t>` and throws on an unknown path, `find` returns `std::optional<Data>`, `contains` checks availability, and `text` returns a `std::string_view`.

## vcpkg

The vcpkg port name is `erelia-sparkle`. The distinct port name avoids ambiguity with other projects named Sparkle while preserving Sparkle's existing CMake package and target names.

The port is currently staged in this repository as an overlay while preparation for contribution to the official Microsoft vcpkg curated registry is completed. After upstream acceptance, consumers will be able to declare:

```json
{
  "dependencies": [
    {
      "name": "erelia-sparkle",
      "features": [ "all" ]
    }
  ]
}
```

and continue using the normal CMake interface:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS All)
target_link_libraries(my_target PRIVATE sparkle::all)
```

The staged overlay is located at `ports/erelia-sparkle`; CI validates the package using independent consumers.

## Optional TestLibrary

Sparkle can install reusable test utilities without building Sparkle's own test suite.

With the vcpkg port, enable the `test-library` feature. The installed CMake component is then consumed with:

```cmake
find_package(sparkle CONFIG REQUIRED COMPONENTS TestLibrary)
target_link_libraries(my_tests PRIVATE Sparkle::TestLibrary)
```

The TestLibrary remains independent from GoogleTest. Its OpenGL capture utilities currently require Windows/WGL.

## Prebuilt Windows packages

Sparkle also publishes revision-pinned Windows prebuilt packages for controlled downstream CI. These packages are separate from the public vcpkg distribution model and are useful for projects that want to avoid rebuilding Sparkle for every CI run.

See [prebuilt Windows package documentation](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Projects/Sparkle/Docs/prebuilt-windows-package.md).

## Building Sparkle

With vcpkg available through `VCPKG_ROOT` and clang-cl on Windows:

```powershell
cmake --preset release -DCMAKE_CXX_COMPILER=clang-cl
cmake --build --preset release
```

To build and run the unit-test suite with the root manifest's `tests` feature:

```powershell
cmake --workflow --preset testRelease
```

## Contributing

See [AGENTS.md](AGENTS.md) for repository development instructions and [test organization](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Projects/Sparkle/Tests/README.md).
Internal design records and historical plans are maintained separately by Erelia Studio.

## License

Sparkle's own source is distributed under the [MIT License](LICENSE).

The bundled Liberation Sans default font is distributed under the SIL Open Font License 1.1. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [resources/fonts/LICENSE-Liberation.txt](resources/fonts/LICENSE-Liberation.txt).

## Network message subscriptions

Clients, servers, and routed node endpoints expose typed `messageDispatcher()` subscriptions. Call `treatMessages()` from the owning update loop to process received messages. See [network message dispatch](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Projects/Sparkle/Docs/network-message-dispatch.md) for callbacks, reply routing, and lifetime rules.
