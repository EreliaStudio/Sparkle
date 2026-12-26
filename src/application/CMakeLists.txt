set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)

add_subdirectory(input)
add_subdirectory(event)
add_subdirectory(widget)
add_subdirectory(window)
add_subdirectory(runtime)
add_subdirectory(clipboard)

sparkle_add_interface_module(sparkle_application application)
sparkle_link_libraries(sparkle_application INTERFACE
    sparkle_application_clipboard
    sparkle_application_event
    sparkle_application_input
    sparkle_application_runtime
    sparkle_application_widget
    sparkle_application_window
)
