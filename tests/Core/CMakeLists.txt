find_package(GTest REQUIRED)

include(GoogleTest)

file(GLOB_RECURSE SPARKLE_CORE_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Stress/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/MemorySafety/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/*.cpp"
)

add_executable(SparkleCoreTestSuite
    ${SPARKLE_CORE_TEST_SOURCES}
)

target_compile_features(SparkleCoreTestSuite PRIVATE cxx_std_23)
target_compile_definitions(SparkleCoreTestSuite PRIVATE
    SPARKLE_TEST_RESULTS_DIR="${CMAKE_CURRENT_BINARY_DIR}/results"
    SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/voxel/shapes"
)
target_include_directories(SparkleCoreTestSuite PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/helpers
    ${SPARKLE_SOURCE_DIR}
)
target_link_libraries(SparkleCoreTestSuite
    PRIVATE
        sparkle::core
        sparkle::engine
        GTest::gtest_main
)
set_target_properties(SparkleCoreTestSuite PROPERTIES CXX_EXTENSIONS OFF)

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

sparkle_discover_category(SparkleCoreTestSuite Core
    "${repeatConcurrency}" "Core;Stress;RepeatConcurrency")
sparkle_discover_category(SparkleCoreTestSuite Core
    "${repeatRandomized}" "Core;Stress;Randomized;RepeatRandomized")
sparkle_discover_category(SparkleCoreTestSuite Core
    "${randomizedScheduler}" "Core;Stress;Randomized")
sparkle_discover_category(SparkleCoreTestSuite Core
    "${stressSuites}-${repeatConcurrency}:${repeatRandomized}:${randomizedScheduler}" "Core;Stress")
sparkle_discover_category(SparkleCoreTestSuite Core
    "${memorySuites}" "Core;MemorySafety")
sparkle_discover_category(SparkleCoreTestSuite Core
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
sparkle_discover_category(SparkleCoreTestSuite Core
    "${routineRaceCases}" "Core;Stress;MemorySafety;RepeatConcurrency" TIMEOUT 120 RUN_SERIAL TRUE)
sparkle_discover_category(SparkleCoreTestSuite Core
    "${routineRandomCases}" "Core;Stress;MemorySafety;Randomized;RepeatRandomized" TIMEOUT 120 RUN_SERIAL TRUE)
sparkle_discover_category(SparkleCoreTestSuite Core
    "${routineStressSuites}-${routineRaceCases}:${routineRandomCases}" "Core;Stress;MemorySafety" TIMEOUT 120 RUN_SERIAL TRUE)
sparkle_discover_category(SparkleCoreTestSuite Core
    "${routineSuites}" "Core;Fast;MemorySafety" TIMEOUT 30)
sparkle_discover_category(SparkleCoreTestSuite Core
    "${voxelPerformance}" "Core;Performance;Benchmark;Randomized" RUN_SERIAL TRUE)
sparkle_discover_category(SparkleCoreTestSuite Core
    "RaycastBenchmark.SparsePerformanceRegression" "Core;Performance;Benchmark" RUN_SERIAL TRUE)
sparkle_discover_category(SparkleCoreTestSuite Core
    "${benchmarkSuites}-${voxelPerformance}:RaycastBenchmark.SparsePerformanceRegression" "Core;Benchmark" RUN_SERIAL TRUE)
sparkle_discover_category(SparkleCoreTestSuite Core
    "*-${stressSuites}:${memorySuites}:${lifecycleCases}:${benchmarkSuites}:${routineSuites}:${routineStressSuites}" "Core;Fast")

# Separate executable: allocation interception must never affect timing or regular TUs.
add_executable(SparkleBVHMemoryBenchmark
    BenchmarkInstrumentation/bvh_memory_benchmark.cpp
)
target_compile_features(SparkleBVHMemoryBenchmark PRIVATE cxx_std_23)
target_link_libraries(SparkleBVHMemoryBenchmark PRIVATE sparkle::core sparkle::engine GTest::gtest_main)
set_target_properties(SparkleBVHMemoryBenchmark PROPERTIES CXX_EXTENSIONS OFF)
# Existing CI explicitly builds SparkleCoreTestSuite.
add_dependencies(SparkleCoreTestSuite SparkleBVHMemoryBenchmark)
sparkle_discover_category(SparkleBVHMemoryBenchmark Core
    "BVHMemoryBenchmark.*:ColliderLifecycleMemoryBenchmark.*:ShapeCastMemoryBenchmark.*" "Core;Benchmark" RUN_SERIAL TRUE TIMEOUT 120)
