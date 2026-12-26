sparkle_add_core_test_suite(sparkle_tests_engine_collision
    MODULE_LABEL module-engine-collision
    MODULE_TARGET sparkle_engine_collision
    PREFIX Engine.Collision
    SOURCES
        angular_shape_cast_test.cpp
        mesh_only_shape_cast_test.cpp
        raycast_integration_test.cpp
        shape_cast_integration_test.cpp
        shape_cast_lifecycle_test.cpp
        collider_lifecycle_benchmark.cpp
        mesh_only_collision_benchmark.cpp
        primitive_collider_benchmark.cpp
        raycast_benchmark.cpp
        shape_cast_benchmark.cpp
        collider_group_test.cpp
        collider_test.cpp
        composite_collider_test.cpp
        contact_math_test.cpp
        discrete_contact_regression_test.cpp
        mesh_contact_test.cpp
        mesh_only_geometry_cast_test.cpp
        model_3d_collider_test.cpp
        penetration_solver_test.cpp
        primitive_collider_test.cpp
        raycast_geometry_test.cpp
        raycast_test.cpp
        shape_cast_properties_test.cpp
        shape_cast_test.cpp
        mesh_bvh_test.cpp
        mesh_intersection_test.cpp
    LINKS sparkle::engine::collision sparkle::engine::voxel sparkle::core::geometry sparkle::engine::runtime
)

# Separate executable: allocation interception must never affect timing or regular TUs.
add_executable(SparkleBVHMemoryBenchmark
    bvh_memory_benchmark.cpp
)
target_compile_features(SparkleBVHMemoryBenchmark PRIVATE cxx_std_23)
target_link_libraries(SparkleBVHMemoryBenchmark PRIVATE
    sparkle::engine::collision
    sparkle::engine::runtime
    sparkle::core::geometry
    GTest::gtest_main
)
set_target_properties(SparkleBVHMemoryBenchmark PROPERTIES CXX_EXTENSIONS OFF)
if(WIN32)
    target_compile_definitions(SparkleBVHMemoryBenchmark PRIVATE NOMINMAX)
endif()
sparkle_add_test_metadata(SparkleBVHMemoryBenchmark module-engine-collision Engine.Collision)
add_dependencies(sparkle_tests_engine_collision SparkleBVHMemoryBenchmark)
sparkle_discover_category(SparkleBVHMemoryBenchmark Engine.Collision
    "BVHMemoryBenchmark.*:ColliderLifecycleMemoryBenchmark.*:ShapeCastMemoryBenchmark.*"
    "Core;Benchmark" RUN_SERIAL TRUE TIMEOUT 120)

# Interactive validation scene; not discovered by CTest or included in coverage.
if(SPARKLE_BUILD_GRAPHICS)
    add_executable(SparkleCharacterMovementShowcase
        character_movement_showcase.cpp
    )
    target_compile_features(SparkleCharacterMovementShowcase PRIVATE cxx_std_23)
    set_target_properties(SparkleCharacterMovementShowcase PROPERTIES CXX_EXTENSIONS OFF)
    if(WIN32)
        target_compile_definitions(SparkleCharacterMovementShowcase PRIVATE NOMINMAX)
    endif()
    target_include_directories(SparkleCharacterMovementShowcase PRIVATE
        ${SPARKLE_TESTS_HELPERS_DIR}
    )
    target_link_libraries(SparkleCharacterMovementShowcase PRIVATE sparkle::application::input sparkle::application::runtime sparkle::application::window sparkle::core::geometry sparkle::core::runtime sparkle::engine::collision sparkle::engine::ecs3d sparkle::engine::engine_runtime sparkle::engine::engine_widget sparkle::engine::light sparkle::engine::physics sparkle::engine::rendering)
endif()
sparkle_discover_core_suite(sparkle_tests_engine_collision)
