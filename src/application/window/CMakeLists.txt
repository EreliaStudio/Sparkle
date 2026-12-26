sparkle_add_static_module(sparkle_application_window application::window
    "${PROJECT_SOURCE_DIR}/src/application/window/window.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/window/window_native.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/window/window_state.cpp"
)

sparkle_link_libraries(sparkle_application_window PUBLIC sparkle_application_input sparkle_application_widget sparkle_core_base sparkle_core_container sparkle_core_math sparkle_core_runtime sparkle_gpu_rendering sparkle_kernel_window)

sparkle_add_module_headers(sparkle_application_window
    "include/application/window.hpp"
)

sparkle_register_module_tests(sparkle_application_window)
