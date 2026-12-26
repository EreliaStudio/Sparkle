sparkle_add_graphics_test_suite(sparkle_tests_application_event
    MODULE_LABEL module-application-event
    MODULE_TARGET sparkle_application_event
    PREFIX Application.Event
    MAIN basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::application::event sparkle::application::input sparkle::application::window sparkle::gpu::rendering
    SOURCES
        event_dispatcher_test.cpp
        event_test.cpp
        mouse_moved_event_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_application_event)
