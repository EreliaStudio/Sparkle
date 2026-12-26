sparkle_add_graphics_test_suite(sparkle_tests_gpu_opengl
    MODULE_LABEL module-gpu-opengl
    MODULE_TARGET sparkle_gpu_opengl
    PREFIX Gpu.Opengl
    LINKS sparkle::gpu::opengl sparkle::gpu::rendering sparkle::gpu::resources sparkle::engine::rendering sparkle::engine::voxel sparkle::core::geometry sparkle::application::window sparkle::kernel::window
    SOURCES
        buffer_resources_test.cpp
        framebuffer_test.cpp
        gpu_resource_test.cpp
        point_cubemap_test.cpp
        program_test.cpp
        shared_framebuffer_test.cpp
        texture_sampler_vertex_array_test.cpp
        uniform_test.cpp
        gpu_resource_handle_test.cpp
        mesh_buffer_binding_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_gpu_opengl)
