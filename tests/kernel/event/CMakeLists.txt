sparkle_add_graphics_test_suite(sparkle_tests_kernel_event
    MODULE_LABEL module-kernel-event
    PREFIX Kernel.Event
    MAIN basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::core::base sparkle::kernel::event
    SOURCES
        message_queue_test.cpp
        wake_event_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_kernel_event)
