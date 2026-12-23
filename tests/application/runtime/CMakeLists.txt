sparkle_add_graphics_test_suite(sparkle_tests_application_runtime
    MODULE_LABEL module-application-runtime
    PREFIX Application.Runtime
    LINKS sparkle::application
    SOURCES
        application_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_application_runtime)
