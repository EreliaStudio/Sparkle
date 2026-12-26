if(WIN32)
    add_subdirectory(win32)
elseif(UNIX AND NOT APPLE)
    add_subdirectory(linux)
else()
    message(FATAL_ERROR "Sparkle graphics currently supports Windows and Linux/X11 only")
endif()

sparkle_link_libraries(sparkle_kernel_event PUBLIC sparkle_core_math)
if(WIN32)
    sparkle_link_libraries(sparkle_kernel_event PRIVATE user32)
elseif(UNIX AND NOT APPLE)
    sparkle_link_libraries(sparkle_kernel_event PRIVATE sparkle_kernel_window X11::X11)
endif()

sparkle_add_module_headers(sparkle_kernel_event
    "include/kernel/event/message_queue.hpp"
    "include/kernel/event/wake_event.hpp"
)

sparkle_add_module_owned_files(sparkle_kernel_event
    source
        "src/kernel/event/win32/message_queue.cpp"
        "src/kernel/event/win32/wake_event.cpp"
)

sparkle_register_module_tests(sparkle_kernel_event)
