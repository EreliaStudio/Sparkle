if(WIN32)
    set(SPARKLE_KERNEL_EVENT_TEST_SOURCES
        message_queue_test.cpp
        wake_event_test.cpp
    )
else()
    set(SPARKLE_KERNEL_EVENT_TEST_SOURCES
        linux_message_queue_test.cpp
        linux_wake_event_test.cpp
    )
endif()

sparkle_add_graphics_test_suite(sparkle_tests_kernel_event
    MODULE_LABEL module-kernel-event
    MODULE_TARGET sparkle_kernel_event
    PREFIX Kernel.Event
    MAIN basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::core::base sparkle::kernel::event
    SOURCES
        ${SPARKLE_KERNEL_EVENT_TEST_SOURCES}
)
sparkle_discover_graphics_suite(sparkle_tests_kernel_event)
