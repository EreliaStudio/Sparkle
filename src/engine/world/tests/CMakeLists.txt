sparkle_add_core_test_suite(sparkle_tests_engine_world
    MODULE_LABEL module-engine-world
    MODULE_TARGET sparkle_engine_world
    PREFIX Engine.World
    SOURCES
        biome_generator_test.cpp
        simulation_multiobserver_integration_test.cpp
        surface_generation_test.cpp
        voxel_chunk_test.cpp
        world_streaming_system_test.cpp
        biome_generation_benchmark.cpp
        chunk_mesher_performance_test.cpp
        prefab_distribution_test.cpp
        biome_test.cpp
        chunk_collection_test.cpp
        chunk_coordinate_test.cpp
        chunk_requester_test.cpp
        chunk_test.cpp
        generator_dependencies_test.cpp
        generator_test.cpp
        world_observer_test.cpp
    LINKS sparkle::engine::world sparkle::engine::runtime
)
sparkle_discover_core_suite(sparkle_tests_engine_world)
