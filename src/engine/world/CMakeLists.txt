sparkle_add_static_module(sparkle_engine_world engine::world
    "${PROJECT_SOURCE_DIR}/src/engine/world/chunk_interest.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/world/prefab_distribution.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/world/world_observer.cpp"
)

sparkle_link_libraries(sparkle_engine_world PUBLIC sparkle_core_base sparkle_core_container sparkle_core_geometry sparkle_core_math sparkle_core_runtime sparkle_core_threading sparkle_engine_collision sparkle_engine_ecs sparkle_engine_ecs3d sparkle_engine_physics sparkle_engine_voxel)

sparkle_add_module_headers(sparkle_engine_world
    "include/engine/world/biome.hpp"
    "include/engine/world/chunk.hpp"
    "include/engine/world/chunk_collection.hpp"
    "include/engine/world/chunk_filter.hpp"
    "include/engine/world/chunk_interest.hpp"
    "include/engine/world/chunk_requester.hpp"
    "include/engine/world/constants.hpp"
    "include/engine/world/generation_state.hpp"
    "include/engine/world/generator.hpp"
    "include/engine/world/height_map.hpp"
    "include/engine/world/local_chunk_requester.hpp"
    "include/engine/world/pass/surface_biome_distribution_pass.hpp"
    "include/engine/world/pass/surface_height_combination_pass.hpp"
    "include/engine/world/pass/surface_pass.hpp"
    "include/engine/world/surface_biome.hpp"
    "include/engine/world/surface_grid.hpp"
    "include/engine/world/voxel/biome.hpp"
    "include/engine/world/voxel/biome_generation_data.hpp"
    "include/engine/world/voxel/biome_generator.hpp"
    "include/engine/world/voxel/chunk.hpp"
    "include/engine/world/voxel/chunk_collision_system.hpp"
    "include/engine/world/voxel/chunk_geometry_cache.hpp"
    "include/engine/world/voxel/chunk_mesher.hpp"
    "include/engine/world/voxel/pass/prefab_pass.hpp"
    "include/engine/world/voxel/pass/strata_application_pass.hpp"
    "include/engine/world/voxel/pass/strata_generation_pass.hpp"
    "include/engine/world/voxel/prefab_distribution.hpp"
    "include/engine/world/voxel/strata.hpp"
    "include/engine/world/world_observer.hpp"
    "include/engine/world/world_streaming_system.hpp"
)

sparkle_register_module_tests(sparkle_engine_world)
