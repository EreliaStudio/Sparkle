sparkle_add_static_module(sparkle_application_input application::input
    "${PROJECT_SOURCE_DIR}/src/application/input/controller.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/input/keyboard.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/input/mouse.cpp"
)

sparkle_link_libraries(sparkle_application_input PUBLIC sparkle_core_math)

sparkle_add_module_headers(sparkle_application_input
    "include/application/input/controller.hpp"
    "include/application/input/device_context.hpp"
    "include/application/input/input_state.hpp"
    "include/application/input/keyboard.hpp"
    "include/application/input/mouse.hpp"
)

sparkle_register_module_tests(sparkle_application_input)
