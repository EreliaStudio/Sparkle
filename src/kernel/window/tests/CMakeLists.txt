if(WIN32)
    set(SPARKLE_KERNEL_WINDOW_TEST_SOURCES
        winapi_window_test.cpp
        window_class_test.cpp
    )
else()
    set(SPARKLE_KERNEL_WINDOW_TEST_SOURCES
        x11_window_test.cpp
    )
endif()

sparkle_add_graphics_test_suite(sparkle_tests_kernel_window
    MODULE_LABEL module-kernel-window
    MODULE_TARGET sparkle_kernel_window
    PREFIX Kernel.Window
    MAIN basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::core::base sparkle::kernel::event sparkle::kernel::window
    SOURCES
        ${SPARKLE_KERNEL_WINDOW_TEST_SOURCES}
)
sparkle_discover_graphics_suite(sparkle_tests_kernel_window)
