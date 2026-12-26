sparkle_add_graphics_test_suite(sparkle_tests_engine_lighting
    MODULE_LABEL module-engine-lighting
    MODULE_TARGET sparkle_engine_lighting
    PREFIX Engine.Lighting
    LINKS sparkle::engine::lighting sparkle::engine::engine_runtime sparkle::engine::rendering
    SOURCES
        forward_lighting_gpu_test.cpp
        light_channel_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_engine_lighting)
