sparkle_add_graphics_test_suite(sparkle_tests_gpu_rendering
    MODULE_LABEL module-gpu-rendering
    MODULE_TARGET sparkle_gpu_rendering
    PREFIX Gpu.Rendering
    LINKS sparkle::gpu::rendering sparkle::gpu::opengl sparkle::gpu::resources sparkle::ui::style sparkle::application::widget sparkle::application::window sparkle::kernel::window
    SOURCES
        window_surface_test.cpp
        render_command_integration_test.cpp
        draw_font_render_command_test.cpp
        nine_slice_render_command_test.cpp
        sprite_render_command_test.cpp
        text_render_command_test.cpp
        render_to_framebuffer_command_test.cpp
        clear_render_command_test.cpp
        draw_color_mesh_render_command_test.cpp
        draw_texture_mesh_render_command_test.cpp
        image_render_command_test.cpp
        render_command_test.cpp
        render_pass_test.cpp
        render_snapshot_contributor_trait_test.cpp
        render_snapshot_test.cpp
        scissor_render_command_test.cpp
        viewport_render_command_test.cpp
        viewport_uniform_render_command_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_gpu_rendering)
