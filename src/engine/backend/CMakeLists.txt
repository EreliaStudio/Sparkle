sparkle_add_static_module(sparkle_engine_backend engine::backend
    "${PROJECT_SOURCE_DIR}/src/engine/backend/command/draw_engine_view_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/backend/command/engine_view_composition_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/backend/command/engine_view_pass_command.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/backend/command/execute_engine_view_command.cpp"
)

sparkle_link_libraries(sparkle_engine_backend
    PUBLIC
        sparkle_core_asset
        sparkle_core_base
        sparkle_core_geometry
        sparkle_core_math
        sparkle_engine_ecs
        sparkle_engine_ecs3d
        sparkle_engine_rendering
        sparkle_engine_shadow_data
        sparkle_gpu_opengl
        sparkle_gpu_rendering
        sparkle_gpu_resources
        sparkle_resources_gpu
)

sparkle_add_module_headers(sparkle_engine_backend
    "include/engine/backend/command/draw_engine_view_command.hpp"
    "include/engine/backend/command/engine_view_composition_command.hpp"
    "include/engine/backend/command/engine_view_pass_command.hpp"
    "include/engine/backend/command/execute_engine_view_command.hpp"
    "include/engine/backend/command/execute_snapshot_render_command.hpp"
)

sparkle_register_module_tests(sparkle_engine_backend)
