add_subdirectory(runtime)
add_subdirectory(window)
add_subdirectory(event)
add_subdirectory(input)
add_subdirectory(widget)

set(SPARKLE_APPLICATION_LAYER_TEST_TARGETS
    sparkle_tests_application_runtime
    sparkle_tests_application_window
    sparkle_tests_application_event
    sparkle_tests_application_input
    sparkle_tests_application_widget
)
if(WIN32)
    add_subdirectory(clipboard)
    list(APPEND SPARKLE_APPLICATION_LAYER_TEST_TARGETS sparkle_tests_application_clipboard)
endif()

add_custom_target(SparkleApplicationTests DEPENDS ${SPARKLE_APPLICATION_LAYER_TEST_TARGETS})
