if(WIN32)
    add_subdirectory(win32)
elseif(UNIX AND NOT APPLE)
    add_subdirectory(x11)
else()
    message(FATAL_ERROR "Sparkle graphics currently supports Windows and Linux/X11 only")
endif()

sparkle_link_libraries(sparkle_kernel_window PUBLIC sparkle_core_math)
if(WIN32)
    sparkle_link_libraries(sparkle_kernel_window PRIVATE user32)
elseif(UNIX AND NOT APPLE)
    sparkle_link_libraries(sparkle_kernel_window PRIVATE X11::X11)
endif()

sparkle_add_module_headers(sparkle_kernel_window
    "include/kernel/window.hpp"
    "include/kernel/window_types.hpp"
)

sparkle_register_module_tests(sparkle_kernel_window)
