sparkle_add_graphics_test_suite(sparkle_tests_application_window
    MODULE_LABEL module-application-window
    MODULE_TARGET sparkle_application_window
    PREFIX Application.Window
    LINKS sparkle::application::window sparkle::application::widget sparkle::application::event sparkle::gpu::rendering sparkle::kernel::window
    SOURCES
        window_native_test.cpp
        window_state_test.cpp
        window_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_application_window)
