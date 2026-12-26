set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)

add_subdirectory(opengl)
add_subdirectory(resources)

sparkle_add_resource("shaders/color_mesh_3d.frag.glsl" gpu)
sparkle_add_resource("shaders/color_mesh_3d.vert.glsl" gpu)
sparkle_add_resource("shaders/draw_color_mesh.frag.glsl" gpu)
sparkle_add_resource("shaders/draw_color_mesh.vert.glsl" gpu)
sparkle_add_resource("shaders/draw_font.frag.glsl" gpu)
sparkle_add_resource("shaders/draw_font.vert.glsl" gpu)
sparkle_add_resource("shaders/draw_texture_mesh.frag.glsl" gpu)
sparkle_add_resource("shaders/draw_texture_mesh.vert.glsl" gpu)
sparkle_add_resource("shaders/engine_view_composition.frag.glsl" gpu)
sparkle_add_resource("shaders/nine_slice.frag.glsl" gpu)
sparkle_add_resource("shaders/nine_slice.vert.glsl" gpu)
sparkle_add_resource("shaders/ray.frag.glsl" gpu)
sparkle_add_resource("shaders/ray.vert.glsl" gpu)
sparkle_add_resource("shaders/shadow_depth.frag.glsl" gpu)
sparkle_add_resource("shaders/shadow_depth.vert.glsl" gpu)
sparkle_add_resource("shaders/shape_cast.vert.glsl" gpu)
sparkle_add_resource("shaders/skybox.frag.glsl" gpu)
sparkle_add_resource("shaders/skybox.vert.glsl" gpu)
sparkle_add_resource("shaders/voxel_opaque.frag.glsl" gpu)
sparkle_add_resource("shaders/voxel_opaque.vert.glsl" gpu)

sparkle_add_interface_module(sparkle_gpu gpu)
sparkle_link_libraries(sparkle_gpu INTERFACE
    sparkle_gpu_opengl
    sparkle_gpu_resources
)

sparkle_finalize_resources()

add_subdirectory(rendering)
sparkle_link_libraries(sparkle_gpu INTERFACE sparkle_gpu_rendering)

