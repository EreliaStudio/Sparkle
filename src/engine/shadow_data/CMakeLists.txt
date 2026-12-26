sparkle_add_static_module(sparkle_engine_shadow_data engine::shadow_data
    "${PROJECT_SOURCE_DIR}/src/engine/shadow_data/contributor.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/shadow_data/projection.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/shadow_data/result_collection.cpp"
)

sparkle_link_libraries(sparkle_engine_shadow_data
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_geometry
        sparkle_core_math
        sparkle_engine_ecs
        sparkle_engine_ecs3d
        sparkle_engine_light
        sparkle_gpu_opengl
        sparkle_gpu_rendering
)

sparkle_register_module_tests()
