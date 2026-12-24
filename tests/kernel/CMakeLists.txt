add_subdirectory(window)
add_subdirectory(event)

add_custom_target(SparkleKernelTests
    DEPENDS
        sparkle_tests_kernel_window
        sparkle_tests_kernel_event
)
