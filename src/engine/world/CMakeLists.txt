sparkle_add_static_module(sparkle_engine_world engine::world
    "${PROJECT_SOURCE_DIR}/src/engine/world/chunk_interest.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/world/prefab_distribution.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/world/world_observer.cpp"
)

sparkle_link_libraries(sparkle_engine_world PUBLIC sparkle_core_base sparkle_core_container sparkle_core_geometry sparkle_core_math sparkle_core_runtime sparkle_core_threading sparkle_engine_collision sparkle_engine_ecs sparkle_engine_ecs3d sparkle_engine_physics sparkle_engine_voxel)

sparkle_register_module_tests()
