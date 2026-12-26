sparkle_add_graphics_test_suite(sparkle_tests_application_runtime
    MODULE_LABEL module-application-runtime
    MODULE_TARGET sparkle_application_runtime
    PREFIX Application.Runtime
    LINKS sparkle::application::runtime sparkle::application::widget sparkle::application::window sparkle::gpu::rendering sparkle::core::runtime
    SOURCES
        application_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_application_runtime)
