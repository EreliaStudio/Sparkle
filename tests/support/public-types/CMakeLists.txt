sparkle_add_graphics_test_suite(sparkle_tests_public_types
    MODULE_LABEL module-public-types
    PREFIX Public.Types
    LINKS sparkle::application::event sparkle::application::input sparkle::application::widget sparkle::core::base sparkle::core::runtime sparkle::engine::ecs sparkle::gpu::opengl sparkle::gpu::rendering sparkle::ui::widget
    SOURCES
        public_types_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_public_types)
