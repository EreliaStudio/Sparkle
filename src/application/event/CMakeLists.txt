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

sparkle_register_module_tests()
