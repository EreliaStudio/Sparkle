sparkle_add_static_module(sparkle_ui_view ui::view
    "${PROJECT_SOURCE_DIR}/src/ui/view/text_model_view.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/view/text_label.cpp"
)

sparkle_link_libraries(sparkle_ui_view
    PUBLIC
        sparkle_application_widget
        sparkle_core_base
        sparkle_core_container
        sparkle_gpu_rendering
        sparkle_gpu_resources
        sparkle_ui_style
)

sparkle_add_module_headers(sparkle_ui_view
    "include/ui/view/model_view.hpp"
    "include/ui/view/text_label.hpp"
    "include/ui/view/text_model_view.hpp"
)

sparkle_register_module_tests(sparkle_ui_view)
