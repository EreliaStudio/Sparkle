sparkle_add_graphics_test_suite(sparkle_tests_gpu_resources
    MODULE_LABEL module-gpu-resources
    MODULE_TARGET sparkle_gpu_resources
    PREFIX Gpu.Resources
    LINKS sparkle::gpu::resources sparkle::ui::style sparkle::application::widget sparkle::core::asset sparkle::core::container sparkle::core::base
    SOURCES
        texture_resolution_test.cpp
        font_size_test.cpp
        font_test.cpp
        image_test.cpp
        material_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_gpu_resources)
