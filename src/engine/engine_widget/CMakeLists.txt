sparkle_add_static_module(sparkle_engine_engine_widget engine::engine_widget
    "${PROJECT_SOURCE_DIR}/src/engine/engine_widget/engine_widget.cpp"
)

sparkle_link_libraries(sparkle_engine_engine_widget PUBLIC sparkle_application_input sparkle_application_widget sparkle_core_base sparkle_core_container sparkle_core_runtime sparkle_engine_backend sparkle_engine_engine_runtime sparkle_gpu_rendering)

sparkle_add_module_headers(sparkle_engine_engine_widget
    "include/engine/engine_widget.hpp"
)

sparkle_register_module_tests()
