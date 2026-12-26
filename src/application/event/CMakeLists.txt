sparkle_add_static_module(sparkle_application_event application::event
    "${PROJECT_SOURCE_DIR}/src/application/event/event.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/event/event_dispatcher.cpp"
)

sparkle_link_libraries(sparkle_application_event
    PUBLIC
        sparkle_application_input
        sparkle_core_base
        sparkle_core_container
        sparkle_core_threading
        sparkle_kernel_window
)

sparkle_add_module_headers(sparkle_application_event
    "include/application/event/event.hpp"
    "include/application/event/event_dispatcher.hpp"
    "include/application/event/record.hpp"
)

sparkle_register_module_tests(sparkle_application_event)
