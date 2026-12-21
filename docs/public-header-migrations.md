# Public header migrations

The v0.1.6 structural cleanup moved a small number of public headers so their
directory ownership matches their CMake target. Update includes as follows:

| Previous header | New header | Notes |
| --- | --- | --- |
| `engine/rendering/model_3d_renderer.hpp` | `engine/model3d/renderer.hpp` | `Model3DRenderer` belongs to the model-3D rendering composition (`sparkle_model3d_rendering`). |
| `engine/rendering/color_mesh_model_3d.hpp` | `engine/model3d/color_mesh_model.hpp` | `ColorMeshModelElement` / `ColorMeshModel3D` belong with the model-3D rendering headers. |
| `engine/rendering/command/draw_voxel_command.hpp` | `engine/voxel/draw_voxel_command.hpp` | `DrawVoxelCommand` is implemented by `sparkle_voxel_rendering`. |
| `engine/light/result_collection.hpp` | `engine/shadow_map/result_collection.hpp` | `ShadowMap::ResultCollection` belongs with the shadow-map result domain; `engine/shadow_map/result.hpp` remains the canonical `ShadowMap::Result` header. |
| `engine/rendering/bounding_box_renderer.hpp` | `engine/rendering3d/bounding_box_renderer.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |
| `engine/rendering/collider_renderer.hpp` | `engine/rendering3d/collider_renderer.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |
| `engine/rendering/color_mesh_3d_renderer.hpp` | `engine/rendering3d/color_mesh_3d_renderer.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |
| `engine/rendering/command/draw_skybox_command.hpp` | `engine/rendering3d/command/draw_skybox_command.hpp` | 3D skybox command implemented by `sparkle_rendering3d`. |
| `engine/rendering/line_renderer_3d.hpp` | `engine/rendering3d/line_renderer_3d.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |
| `engine/rendering/ray_renderer.hpp` | `engine/rendering3d/ray_renderer.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |
| `engine/rendering/shape_cast_renderer.hpp` | `engine/rendering3d/shape_cast_renderer.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |
| `engine/rendering/skybox.hpp` | `engine/rendering3d/skybox.hpp` | 3D component implemented by `sparkle_rendering3d`. |
| `engine/rendering/transform_gizmo_3d.hpp` | `engine/rendering3d/transform_gizmo_3d.hpp` | 3D renderer implemented by `sparkle_rendering3d`. |

The mixed rendering wrapper headers were split by dimension:

| Header | Generic class | 2D class header | 3D class header |
| --- | --- | --- | --- |
| `engine/rendering/rendering_behaviour.hpp` | `RenderingBehaviour` (unchanged) | `engine/rendering2d/rendering_behaviour.hpp` | `engine/rendering3d/rendering_behaviour.hpp` |
| `engine/rendering/rendering_component.hpp` | `RenderingComponent` (unchanged) | `engine/rendering2d/rendering_component.hpp` | `engine/rendering3d/rendering_component.hpp` |
| `engine/rendering/rendering_entity.hpp` | `RenderingEntity` (unchanged) | `engine/rendering2d/rendering_entity.hpp` | `engine/rendering3d/rendering_entity.hpp` |

The umbrella headers (`sparkle_graphics.hpp` and `sparkle.hpp`) include the
new canonical paths, and `tests/PublicHeaders` compiles every installed
header. Update direct includes to the new paths when migrating downstream
code.
