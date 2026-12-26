sparkle_add_graphics_test_suite(sparkle_tests_application_input
    MODULE_LABEL module-application-input
    MODULE_TARGET sparkle_application_input
    PREFIX Application.Input
    MAIN basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::application::input sparkle::core::patterns sparkle::core::runtime
    SOURCES
        updatable_by_device_trait_test.cpp
        input_state_test.cpp
        keyboard_test.cpp
        mouse_test.cpp
        controller_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_application_input)
