sparkle_add_static_module(sparkle_gpu_rendering gpu::rendering
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/clear_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/draw_color_mesh_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/draw_font_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/draw_texture_mesh_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/image_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/nine_slice_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/render_to_framebuffer_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/scissor_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/sprite_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/text_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/viewport_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/command/viewport_uniform_render_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/render_pass.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/rendering/render_snapshot.cpp"
)

sparkle_link_libraries(sparkle_gpu_rendering PUBLIC sparkle_core_asset sparkle_core_base sparkle_core_geometry sparkle_core_math sparkle_core_runtime sparkle_gpu_opengl sparkle_gpu_resources sparkle_kernel_window sparkle_kernel_opengl sparkle_resources_gpu GLEW::GLEW OpenGL::GL)

if(WIN32)
    sparkle_link_libraries(sparkle_gpu_rendering PRIVATE user32)
endif()

sparkle_add_module_headers(sparkle_gpu_rendering
    "include/gpu/rendering/command/clear_render_command.hpp"
    "include/gpu/rendering/command/draw_color_mesh_render_command.hpp"
    "include/gpu/rendering/command/draw_font_render_command.hpp"
    "include/gpu/rendering/command/draw_texture_mesh_render_command.hpp"
    "include/gpu/rendering/command/image_render_command.hpp"
    "include/gpu/rendering/command/nine_slice_render_command.hpp"
    "include/gpu/rendering/command/render_to_framebuffer_command.hpp"
    "include/gpu/rendering/command/scissor_render_command.hpp"
    "include/gpu/rendering/command/sprite_render_command.hpp"
    "include/gpu/rendering/command/text_render_command.hpp"
    "include/gpu/rendering/command/viewport_render_command.hpp"
    "include/gpu/rendering/command/viewport_uniform_render_command.hpp"
    "include/gpu/rendering/render_command.hpp"
    "include/gpu/rendering/render_pass.hpp"
    "include/gpu/rendering/render_snapshot.hpp"
    "include/gpu/rendering/render_snapshot_contributor_trait.hpp"
)

sparkle_register_module_tests(sparkle_gpu_rendering)
