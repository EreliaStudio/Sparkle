find_package(GTest REQUIRED)

include(GoogleTest)

file(GLOB_RECURSE SPARKLE_ALL_CORE_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Stress/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/MemorySafety/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/*.cpp"
)

file(GLOB_RECURSE SPARKLE_BASE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/base/*.cpp")
list(APPEND SPARKLE_BASE_TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Unit/file_utils_test.cpp")
file(GLOB_RECURSE SPARKLE_TYPE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/type/*.cpp")
file(GLOB_RECURSE SPARKLE_CONTRACT_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/contract/*.cpp")
file(GLOB_RECURSE SPARKLE_CONTAINER_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/container/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/Stress/container/*.cpp")
file(GLOB_RECURSE SPARKLE_MATH_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/math/*.cpp")
file(GLOB_RECURSE SPARKLE_DESIGN_PATTERN_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/design_pattern/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/Stress/design_pattern/*.cpp")
file(GLOB_RECURSE SPARKLE_RUNTIME_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/runtime/*.cpp")
file(GLOB_RECURSE SPARKLE_GEOMETRY_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/geometry/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/Performance/geometry/*.cpp")
set(SPARKLE_PRIMITIVE3D_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/geometry/primitive3d_mesh_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/geometry/primitive_geometry_mesh_test.cpp"
)
list(REMOVE_ITEM SPARKLE_GEOMETRY_TEST_SOURCES ${SPARKLE_PRIMITIVE3D_TEST_SOURCES})
file(GLOB_RECURSE SPARKLE_ASSET_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/asset/*.cpp")
file(GLOB_RECURSE SPARKLE_SYSTEM_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/system/*.cpp")
file(GLOB_RECURSE SPARKLE_THREADING_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Unit/threading/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/Stress/threading/*.cpp")
file(GLOB_RECURSE SPARKLE_NETWORK_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/network/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/network/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Stress/network/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/MemorySafety/network/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/network/*.cpp"
)
file(GLOB_RECURSE SPARKLE_SIMULATION_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/MemorySafety/simulation/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/*.cpp"
)
set(SPARKLE_SIMULATION_CORE_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/contextualizable_trait_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/entity_attachment_collection_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/entity_attachment_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/entity_category_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/query_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/registry_query_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/registry_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/system_uniqueness_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/threading/void_task_test.cpp"
)
set(SPARKLE_SIMULATION2D_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/transform2d_test.cpp"
)
set(SPARKLE_SIMULATION3D_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/entity3d_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/entity_life_cycle_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/geometry/mesh_filter_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/transform3d_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/client_entity_hierarchy_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/entity_hierarchy_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/publishable_entity_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/server_entity_hierarchy_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/MemorySafety/simulation/server_entity_hierarchy_tracking_test.cpp"
)
file(GLOB_RECURSE SPARKLE_MODEL3D_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/model3d/*.cpp"
)
set(SPARKLE_LIGHT_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/light_components_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/light_prioritizer_test.cpp"
)
file(GLOB_RECURSE SPARKLE_COLLISION_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/collision/*.cpp"
)
list(APPEND SPARKLE_COLLISION_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/geometry/mesh_bvh_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/geometry/mesh_intersection_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/angular_shape_cast_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/mesh_only_shape_cast_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/raycast_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/shape_cast_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/shape_cast_lifecycle_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/collider_lifecycle_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/mesh_only_collision_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/primitive_collider_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/raycast_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/shape_cast_benchmark.cpp"
)
set(SPARKLE_PHYSICS_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/capsule_voxel_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/collider_trigger_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/penetration_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/physics_motion_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/capsule_voxel_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/collider_trigger_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/mesh_pair_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/collision/physics_motion_benchmark.cpp"
)
file(GLOB_RECURSE SPARKLE_VOXEL_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/voxel/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/voxel/*.cpp"
)
list(REMOVE_ITEM SPARKLE_VOXEL_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/voxel/prefab_distribution_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/voxel/biome_generator_test.cpp"
)
file(GLOB_RECURSE SPARKLE_WORLD_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/world/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/world/*.cpp"
)
list(APPEND SPARKLE_WORLD_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/simulation/voxel/prefab_distribution_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/voxel/biome_generator_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/voxel/biome_generation_benchmark.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/simulation/voxel/chunk_mesher_performance_test.cpp"
)
set(SPARKLE_SIMULATION_RUNTIME_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/engine_services_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/simulation/simulation_test.cpp"
)

function(sparkle_add_core_test_suite target)
    cmake_parse_arguments(ARG "" "" "SOURCES;LINKS" ${ARGN})
    add_executable(${target} ${ARG_SOURCES})
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE
        SPARKLE_TEST_RESULTS_DIR="${CMAKE_CURRENT_BINARY_DIR}/results"
        SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/voxel/shapes"
    )
    target_include_directories(${target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers
        ${SPARKLE_SOURCE_DIR}
    )
    target_link_libraries(${target} PRIVATE ${ARG_LINKS} GTest::gtest_main)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
endfunction()

sparkle_add_core_test_suite(SparkleBaseTestSuite SOURCES ${SPARKLE_BASE_TEST_SOURCES} LINKS sparkle::base sparkle::type)
sparkle_add_core_test_suite(SparkleTypeTestSuite SOURCES ${SPARKLE_TYPE_TEST_SOURCES} LINKS sparkle::type)
sparkle_add_core_test_suite(SparkleContractTestSuite SOURCES ${SPARKLE_CONTRACT_TEST_SOURCES} LINKS sparkle::container)
sparkle_add_core_test_suite(SparkleContainerTestSuite SOURCES ${SPARKLE_CONTAINER_TEST_SOURCES} LINKS sparkle::container sparkle::type)
sparkle_add_core_test_suite(SparkleMathTestSuite SOURCES ${SPARKLE_MATH_TEST_SOURCES} LINKS sparkle::math)
sparkle_add_core_test_suite(SparkleDesignPatternTestSuite SOURCES ${SPARKLE_DESIGN_PATTERN_TEST_SOURCES} LINKS sparkle::design_pattern sparkle::runtime)
sparkle_add_core_test_suite(SparkleRuntimeTestSuite SOURCES ${SPARKLE_RUNTIME_TEST_SOURCES} LINKS sparkle::runtime)
sparkle_add_core_test_suite(SparkleGeometryTestSuite SOURCES ${SPARKLE_GEOMETRY_TEST_SOURCES} LINKS sparkle::geometry)
sparkle_add_core_test_suite(SparklePrimitive3DTestSuite SOURCES ${SPARKLE_PRIMITIVE3D_TEST_SOURCES} LINKS sparkle::primitive3d)
sparkle_add_core_test_suite(SparkleAssetTestSuite SOURCES ${SPARKLE_ASSET_TEST_SOURCES} LINKS sparkle::asset)
sparkle_add_core_test_suite(SparkleSystemTestSuite SOURCES ${SPARKLE_SYSTEM_TEST_SOURCES} LINKS sparkle::system sparkle::type)
sparkle_add_core_test_suite(SparkleThreadingTestSuite SOURCES ${SPARKLE_THREADING_TEST_SOURCES} LINKS sparkle::threading)
sparkle_add_core_test_suite(SparkleNetworkTestSuite SOURCES ${SPARKLE_NETWORK_TEST_SOURCES} LINKS sparkle::network)
sparkle_add_core_test_suite(SparkleSimulationCoreTestSuite SOURCES ${SPARKLE_SIMULATION_CORE_TEST_SOURCES} LINKS sparkle::simulation_core sparkle::simulation_runtime)
sparkle_add_core_test_suite(SparkleSimulation2DTestSuite SOURCES ${SPARKLE_SIMULATION2D_TEST_SOURCES} LINKS sparkle::simulation2d)
sparkle_add_core_test_suite(SparkleSimulation3DTestSuite SOURCES ${SPARKLE_SIMULATION3D_TEST_SOURCES} LINKS sparkle::simulation3d sparkle::simulation2d sparkle::simulation_runtime)
sparkle_add_core_test_suite(SparkleModel3DTestSuite SOURCES ${SPARKLE_MODEL3D_TEST_SOURCES} LINKS sparkle::model3d)
sparkle_add_core_test_suite(SparkleLightTestSuite SOURCES ${SPARKLE_LIGHT_TEST_SOURCES} LINKS sparkle::light sparkle::simulation_runtime)
sparkle_add_core_test_suite(SparkleCollisionTestSuite SOURCES ${SPARKLE_COLLISION_TEST_SOURCES} LINKS sparkle::collision sparkle::voxel sparkle::simulation_runtime)
sparkle_add_core_test_suite(SparklePhysicsTestSuite SOURCES ${SPARKLE_PHYSICS_TEST_SOURCES} LINKS sparkle::physics sparkle::world sparkle::simulation_runtime)
sparkle_add_core_test_suite(SparkleVoxelTestSuite SOURCES ${SPARKLE_VOXEL_TEST_SOURCES} LINKS sparkle::voxel)
sparkle_add_core_test_suite(SparkleWorldTestSuite SOURCES ${SPARKLE_WORLD_TEST_SOURCES} LINKS sparkle::world sparkle::simulation_runtime)
sparkle_add_core_test_suite(SparkleSimulationRuntimeTestSuite SOURCES ${SPARKLE_SIMULATION_RUNTIME_TEST_SOURCES} LINKS sparkle::simulation_runtime)

set(SPARKLE_CORE_FAMILY_TEST_TARGETS
    SparkleBaseTestSuite
    SparkleTypeTestSuite
    SparkleContractTestSuite
    SparkleContainerTestSuite
    SparkleMathTestSuite
    SparkleDesignPatternTestSuite
    SparkleRuntimeTestSuite
    SparkleGeometryTestSuite
    SparklePrimitive3DTestSuite
    SparkleAssetTestSuite
    SparkleSystemTestSuite
    SparkleThreadingTestSuite
)
set(SPARKLE_SIMULATION_TEST_TARGETS
    SparkleSimulationCoreTestSuite
    SparkleSimulation2DTestSuite
    SparkleSimulation3DTestSuite
    SparkleModel3DTestSuite
    SparkleLightTestSuite
    SparkleCollisionTestSuite
    SparklePhysicsTestSuite
    SparkleVoxelTestSuite
    SparkleWorldTestSuite
    SparkleSimulationRuntimeTestSuite
)
set(SPARKLE_RUNTIME_TEST_TARGETS
    ${SPARKLE_CORE_FAMILY_TEST_TARGETS}
    SparkleNetworkTestSuite
    ${SPARKLE_SIMULATION_TEST_TARGETS}
)

set(SPARKLE_ASSIGNED_TEST_SOURCES
    ${SPARKLE_BASE_TEST_SOURCES}
    ${SPARKLE_TYPE_TEST_SOURCES}
    ${SPARKLE_CONTRACT_TEST_SOURCES}
    ${SPARKLE_CONTAINER_TEST_SOURCES}
    ${SPARKLE_MATH_TEST_SOURCES}
    ${SPARKLE_DESIGN_PATTERN_TEST_SOURCES}
    ${SPARKLE_RUNTIME_TEST_SOURCES}
    ${SPARKLE_GEOMETRY_TEST_SOURCES}
    ${SPARKLE_PRIMITIVE3D_TEST_SOURCES}
    ${SPARKLE_ASSET_TEST_SOURCES}
    ${SPARKLE_SYSTEM_TEST_SOURCES}
    ${SPARKLE_THREADING_TEST_SOURCES}
    ${SPARKLE_NETWORK_TEST_SOURCES}
    ${SPARKLE_SIMULATION_CORE_TEST_SOURCES}
    ${SPARKLE_SIMULATION2D_TEST_SOURCES}
    ${SPARKLE_SIMULATION3D_TEST_SOURCES}
    ${SPARKLE_MODEL3D_TEST_SOURCES}
    ${SPARKLE_LIGHT_TEST_SOURCES}
    ${SPARKLE_COLLISION_TEST_SOURCES}
    ${SPARKLE_PHYSICS_TEST_SOURCES}
    ${SPARKLE_VOXEL_TEST_SOURCES}
    ${SPARKLE_WORLD_TEST_SOURCES}
    ${SPARKLE_SIMULATION_RUNTIME_TEST_SOURCES}
)
set(SPARKLE_UNIQUE_ASSIGNED_TEST_SOURCES ${SPARKLE_ASSIGNED_TEST_SOURCES})
list(REMOVE_DUPLICATES SPARKLE_UNIQUE_ASSIGNED_TEST_SOURCES)
list(LENGTH SPARKLE_ASSIGNED_TEST_SOURCES SPARKLE_ASSIGNED_COUNT)
list(LENGTH SPARKLE_UNIQUE_ASSIGNED_TEST_SOURCES SPARKLE_UNIQUE_ASSIGNED_COUNT)
if(NOT SPARKLE_ASSIGNED_COUNT EQUAL SPARKLE_UNIQUE_ASSIGNED_COUNT)
    message(FATAL_ERROR "A Core test source is assigned to more than one family")
endif()
list(REMOVE_ITEM SPARKLE_ALL_CORE_TEST_SOURCES ${SPARKLE_ASSIGNED_TEST_SOURCES})
if(SPARKLE_ALL_CORE_TEST_SOURCES)
    message(FATAL_ERROR "Unassigned Core test sources: ${SPARKLE_ALL_CORE_TEST_SOURCES}")
endif()

# Keep test names and labels stable while partitioning the executables.
# Each filter only discovers cases present in the target being registered.
function(sparkle_discover_core_suite target)
    # Explicit suite registration; the complement includes every unclassified test.
    # The two lifecycle regressions intentionally run both normally and under ASan.
    string(JOIN ":" stressSuites
        "DoubleBufferStressTest.*"
        "EntityHierarchyStressTest.*"
        "NetworkStressTest.*"
        "MesherFixtures.*"
        "PublishableStressTest.*"
    )
    string(JOIN ":" memorySuites
        "EntityHierarchyMemorySafetyTest.*"
        "NetworkMemorySafetyTest.*"
        "PublishableMemorySafetyTest.*"
    )
    string(JOIN ":" lifecycleCases
        "NetworkConcurrencyTest.ClientDestructor*"
        "ColliderTest.OwnerDestroyedBeforeExternalCollider"
        "ColliderTest.EngineAndOwnerDestructionDetachSurvivingCollider"
        "ColliderTest.ExternalColliderDestructionAndStandaloneIndexTransfer"
        "ColliderTest.EngineDestroyedBeforeEntityAndOwnedCollider"
        "ColliderTest.DestroyingParentDetachesSurvivingChildHierarchy"
        "ColliderTest.ReciprocalContactsFollowLifecycleAndFilters"
        "ColliderTest.BoundsOverlapAloneDoesNotEmitCollisionEvents"
        "ColliderTest.CallbackMovementQueuesReciprocalExitWithoutRecursion"
        "ColliderTest.AncestorDeactivationAndDestructionRemoveContacts"
        "Model3DColliderTest.*"
        "RaycastIntegrationTest.*"
        "CompositeColliderTest.*"
        "ColliderGroupTest.*"
        "MeshOnlyShapeCastTest.*"
        "ShapeCastIntegrationTest.*"
        "AngularShapeCastIntegrationTest.*"
        "EngineServicesTest.*"
        "DiscreteContactRegressionTest.*"
        "PenetrationIntegrationTest.*"
        "ColliderTriggerTest.*"
    )
    set(repeatConcurrency "NetworkStressTest.ManyClientsConnectAndExchangeConcurrently")
    set(repeatRandomized "NetworkStressTest.SeededRandomPayloadsPreserveEveryByte")
    set(randomizedScheduler "NetworkStressTest.SeededSchedulerAccountsForRandomPagesAndPriorities")

    sparkle_discover_category(${target} Core
        "${repeatConcurrency}" "Core;Stress;RepeatConcurrency")
    sparkle_discover_category(${target} Core
        "${repeatRandomized}" "Core;Stress;Randomized;RepeatRandomized")
    sparkle_discover_category(${target} Core
        "${randomizedScheduler}" "Core;Stress;Randomized")
    sparkle_discover_category(${target} Core
        "${stressSuites}-${repeatConcurrency}:${repeatRandomized}:${randomizedScheduler}" "Core;Stress")
    sparkle_discover_category(${target} Core
        "${memorySuites}" "Core;MemorySafety")
    sparkle_discover_category(${target} Core
        "${lifecycleCases}" "Core;Fast;Integration;MemorySafety")
    string(JOIN ":" voxelPerformance
        "VoxelChunkPerformanceTest.RandomizedHighExposureCubes16HardBudget"
        "VoxelChunkPerformanceTest.RandomizedMixedShapes16HardBudget"
    )
    set(benchmarkSuites "PerlinPerformanceTest.*:VoxelChunkPerformanceTest.*:VoxelGenerationBenchmark.*:BVHBenchmark.*:ColliderLifecycleBenchmark.*:MeshBoundsBenchmark.*:RaycastBenchmark.*:ShapeCastBenchmark.*:AngularShapeCastBenchmark.*:PhysicsMotionBenchmark.*:MeshPairBenchmark.*:MeshOnlyCollisionBenchmark.*:ColliderTriggerBenchmark.*")
    set(routineSuites "WorkerPoolRoutine.*:GenerationDependencyTest.*:ProfilerTest.TimeMeasurement*")
    set(routineStressSuites "WorkerPoolRoutineStressTest.*:GenerationDependencyStressTest.*")
    set(routineRaceCases "WorkerPoolRoutineStressTest.CompletionAcrossPoolsAndRepeatedSuspensions:WorkerPoolRoutineStressTest.ShutdownRacesWithExternalCompletion")
    set(routineRandomCases "WorkerPoolRoutineStressTest.SeededDependencyGraphs")
    sparkle_discover_category(${target} Core
        "${routineRaceCases}" "Core;Stress;MemorySafety;RepeatConcurrency" TIMEOUT 120 RUN_SERIAL TRUE)
    sparkle_discover_category(${target} Core
        "${routineRandomCases}" "Core;Stress;MemorySafety;Randomized;RepeatRandomized" TIMEOUT 120 RUN_SERIAL TRUE)
    sparkle_discover_category(${target} Core
        "${routineStressSuites}-${routineRaceCases}:${routineRandomCases}" "Core;Stress;MemorySafety" TIMEOUT 120 RUN_SERIAL TRUE)
    sparkle_discover_category(${target} Core
        "${routineSuites}" "Core;Fast;MemorySafety" TIMEOUT 30)
    sparkle_discover_category(${target} Core
        "${voxelPerformance}" "Core;Performance;Benchmark;Randomized" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} Core
        "RaycastBenchmark.SparsePerformanceRegression" "Core;Performance;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} Core
        "${benchmarkSuites}-${voxelPerformance}:RaycastBenchmark.SparsePerformanceRegression" "Core;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} Core
        "*-${stressSuites}:${memorySuites}:${lifecycleCases}:${benchmarkSuites}:${routineSuites}:${routineStressSuites}" "Core;Fast")
endfunction()

foreach(SPARKLE_TEST_TARGET IN LISTS SPARKLE_RUNTIME_TEST_TARGETS)
    sparkle_discover_core_suite(${SPARKLE_TEST_TARGET})
endforeach()

# Separate executable: allocation interception must never affect timing or regular TUs.
add_executable(SparkleBVHMemoryBenchmark
    BenchmarkInstrumentation/bvh_memory_benchmark.cpp
)
target_compile_features(SparkleBVHMemoryBenchmark PRIVATE cxx_std_23)
target_link_libraries(SparkleBVHMemoryBenchmark PRIVATE sparkle::collision sparkle::simulation_runtime GTest::gtest_main)
set_target_properties(SparkleBVHMemoryBenchmark PROPERTIES CXX_EXTENSIONS OFF)
sparkle_discover_category(SparkleBVHMemoryBenchmark Core
    "BVHMemoryBenchmark.*:ColliderLifecycleMemoryBenchmark.*:ShapeCastMemoryBenchmark.*" "Core;Benchmark" RUN_SERIAL TRUE TIMEOUT 120)

add_custom_target(SparkleCoreTestSuites DEPENDS ${SPARKLE_CORE_FAMILY_TEST_TARGETS})
add_custom_target(SparkleNetworkTestSuites DEPENDS SparkleNetworkTestSuite)
add_custom_target(SparkleSimulationTestSuites
    DEPENDS
        SparkleCoreTestSuites
        SparkleNetworkTestSuites
        ${SPARKLE_SIMULATION_TEST_TARGETS}
        SparkleBVHMemoryBenchmark
)
