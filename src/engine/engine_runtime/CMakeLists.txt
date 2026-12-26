sparkle_add_static_module(sparkle_engine_engine_runtime engine::engine_runtime
    "${PROJECT_SOURCE_DIR}/src/engine/engine_runtime/engine.cpp"
)

sparkle_link_libraries(sparkle_engine_engine_runtime
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_engine_backend
        sparkle_engine_ecs
        sparkle_engine_ecs3d
        sparkle_engine_light
        sparkle_engine_lighting
        sparkle_engine_rendering
        sparkle_engine_runtime
        sparkle_engine_shadow
        sparkle_engine_shadow_data
        sparkle_gpu_rendering
)

sparkle_add_module_headers(sparkle_engine_engine_runtime
    "include/engine/engine.hpp"
)

sparkle_register_module_tests(sparkle_engine_engine_runtime)
