# Public header migrations

The v0.1.6 structural cleanup moved a small number of public headers so their
directory ownership matches their CMake target. Update includes as follows:

| Previous header | New header | Notes |
| --- | --- | --- |
| `engine/rendering/model_3d_renderer.hpp` | `engine/model3d/renderer.hpp` | `Model3DRenderer` belongs to the model-3D rendering composition (`sparkle_model3d_rendering`). |
| `engine/rendering/color_mesh_model_3d.hpp` | `engine/model3d/color_mesh_model.hpp` | `ColorMeshModelElement` / `ColorMeshModel3D` belong with the model-3D rendering headers. |
| `engine/rendering/command/draw_voxel_command.hpp` | `engine/voxel/draw_voxel_command.hpp` | `DrawVoxelCommand` is implemented by `sparkle_voxel_rendering`. |
| `engine/light/result.hpp` | `engine/light/result.hpp` | `ShadowMap::Result` moved from `engine/shadow_map/result.hpp` to the lighting layer that owns `Light::Channel` and `ResultCollection`. The old `engine/shadow_map/result.hpp` path remains as a forwarding compatibility header. |

The umbrella headers (`sparkle_graphics.hpp` and `sparkle.hpp`) already include
the new canonical paths, and `tests/PublicHeaders` compiles every installed
header. Update direct includes to the new paths when migrating downstream
code; the old `engine/shadow_map/result.hpp` include remains supported.
