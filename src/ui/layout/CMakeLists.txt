sparkle_add_static_module(sparkle_ui_layout ui::layout
    "${PROJECT_SOURCE_DIR}/src/ui/layout/form_layout.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/layout/grid_layout.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/layout/layout.cpp"
)

sparkle_link_libraries(sparkle_ui_layout PUBLIC sparkle_application_widget sparkle_core_base sparkle_core_math sparkle_core_patterns)

sparkle_add_module_headers(sparkle_ui_layout
    "include/ui/layout/form_layout.hpp"
    "include/ui/layout/grid_layout.hpp"
    "include/ui/layout/layout.hpp"
    "include/ui/layout/linear_layout.hpp"
)

sparkle_register_module_tests(sparkle_ui_layout)
