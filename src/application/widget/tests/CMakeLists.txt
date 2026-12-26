sparkle_add_graphics_test_suite(sparkle_tests_application_widget
    MODULE_LABEL module-application-widget
    MODULE_TARGET sparkle_application_widget
    PREFIX Application.Widget
    LINKS sparkle::application::widget sparkle::gpu::rendering sparkle::core::runtime
    SOURCES
        widget_life_cycle_test.cpp
        widget_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_application_widget)
