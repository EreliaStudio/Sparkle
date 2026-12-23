sparkle_add_graphics_test_suite(sparkle_tests_engine_backend
    MODULE_LABEL module-engine-backend
    PREFIX Engine.Backend
    LINKS sparkle::engine::backend sparkle::engine::engine_runtime
    SOURCES
        camera_uniform_render_command_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_engine_backend)
