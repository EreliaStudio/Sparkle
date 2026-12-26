set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)
add_subdirectory(network)

if(SPARKLE_BUILD_GRAPHICS)
    set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)
    add_subdirectory(window)
    add_subdirectory(event)
    add_subdirectory(opengl)
    add_subdirectory(clipboard)
    set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)
endif()

sparkle_add_interface_module(sparkle_kernel kernel)
sparkle_link_libraries(sparkle_kernel INTERFACE sparkle_kernel_network)
if(SPARKLE_BUILD_GRAPHICS)
    sparkle_link_libraries(sparkle_kernel INTERFACE
        sparkle_kernel_clipboard
        sparkle_kernel_event
        sparkle_kernel_opengl
        sparkle_kernel_window
    )
endif()
