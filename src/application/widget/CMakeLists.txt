sparkle_add_static_module(sparkle_application_widget application::widget
    "${PROJECT_SOURCE_DIR}/src/application/widget/widget.cpp"
)

sparkle_link_libraries(sparkle_application_widget
    PUBLIC
        sparkle_application_event
        sparkle_core_base
        sparkle_core_container
        sparkle_core_math
        sparkle_core_patterns
        sparkle_core_runtime
        sparkle_gpu_rendering
        sparkle_gpu_resources
)

sparkle_add_module_headers(sparkle_application_widget
    "include/application/view_region.hpp"
    "include/application/widget.hpp"
)

sparkle_register_module_tests(sparkle_application_widget)
