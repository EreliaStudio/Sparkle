sparkle_add_core_test_suite(sparkle_tests_engine_physics
    MODULE_LABEL module-engine-physics
    MODULE_TARGET sparkle_engine_physics
    PREFIX Engine.Physics
    SOURCES
        capsule_voxel_integration_test.cpp
        collider_trigger_test.cpp
        penetration_integration_test.cpp
        physics_motion_test.cpp
        chunk_collision_system_test.cpp
        capsule_voxel_benchmark.cpp
        collider_trigger_benchmark.cpp
        mesh_pair_benchmark.cpp
        physics_motion_benchmark.cpp
    LINKS sparkle::engine::physics sparkle::engine::world sparkle::core::geometry sparkle::engine::runtime
)
sparkle_discover_core_suite(sparkle_tests_engine_physics)
