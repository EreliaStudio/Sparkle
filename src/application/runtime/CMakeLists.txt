sparkle_add_static_module(sparkle_application_runtime application::runtime
    "${PROJECT_SOURCE_DIR}/src/application/runtime/application.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/runtime/application_impl.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/runtime/application_platform_runtime.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/runtime/application_render_runtime.cpp"
    "${PROJECT_SOURCE_DIR}/src/application/runtime/application_update_runtime.cpp"
)

sparkle_link_libraries(sparkle_application_runtime PUBLIC sparkle_application_event sparkle_application_input sparkle_application_widget sparkle_application_window sparkle_core_base sparkle_core_container sparkle_core_runtime sparkle_gpu_rendering sparkle_kernel_event sparkle_kernel_opengl sparkle_kernel_window)

sparkle_add_module_headers(sparkle_application_runtime
    "include/application/application.hpp"
    "include/application/runtime/platform_request.hpp"
    "include/application/runtime/render_request.hpp"
    "include/application/runtime/update_request.hpp"
)

sparkle_add_module_owned_files(sparkle_application_runtime private-header
    "src/application/runtime/application_internal.hpp"
)

sparkle_register_module_tests(sparkle_application_runtime)
