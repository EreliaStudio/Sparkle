sparkle_add_static_module(sparkle_engine_shadow engine::shadow
    "${PROJECT_SOURCE_DIR}/src/engine/shadow/rendering_system.cpp"
)

sparkle_link_libraries(sparkle_engine_shadow
    PUBLIC
        sparkle_core_asset
        sparkle_core_base
        sparkle_core_container
        sparkle_core_geometry
        sparkle_core_math
        sparkle_engine_ecs
        sparkle_engine_ecs3d
        sparkle_engine_light
        sparkle_engine_lighting
        sparkle_engine_rendering
        sparkle_engine_shadow_data
        sparkle_gpu_opengl
        sparkle_gpu_rendering
        sparkle_gpu_resources
        sparkle_resources_gpu
)

sparkle_add_module_headers(sparkle_engine_shadow
    "include/engine/shadow/point_budget.hpp"
    "include/engine/shadow/rendering_system.hpp"
)

sparkle_register_module_tests(sparkle_engine_shadow)
