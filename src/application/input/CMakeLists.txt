sparkle_add_static_module(sparkle_application_input application::input
    "${PROJECT_SOURCE_DIR}/src/application/input/controller.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/input/keyboard.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/input/mouse.cpp"
)

sparkle_link_libraries(sparkle_application_input PUBLIC sparkle_core_math)

sparkle_register_module_tests()
