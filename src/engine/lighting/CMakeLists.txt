sparkle_add_static_module(sparkle_engine_lighting engine::lighting
    "${PROJECT_SOURCE_DIR}/src/engine/lighting/system.cpp"
)

sparkle_link_libraries(sparkle_engine_lighting
    PUBLIC
        sparkle_engine_light
        sparkle_engine_shadow_data
        sparkle_gpu_opengl
        sparkle_gpu_rendering
)

sparkle_add_module_headers(sparkle_engine_lighting
    "include/engine/lighting/system.hpp"
)

sparkle_register_module_tests(sparkle_engine_lighting)
