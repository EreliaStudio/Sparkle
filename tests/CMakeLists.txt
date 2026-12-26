# Register non-overlapping GoogleTest partitions with explicit CTest labels.
# Keep the original test names and individual test processes.
find_package(GTest REQUIRED)
if(SPARKLE_BUILD_GRAPHICS)
    find_package(Stb REQUIRED)
endif()
include(GoogleTest)

# Generation profiling is test-only instrumentation; keep it out of the public
# target interface so installed packages do not inherit a test build definition.
add_compile_definitions(SPARKLE_ENABLE_GENERATION_PROFILING)

set(SPARKLE_TESTS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(SPARKLE_TESTS_HELPERS_DIR "${SPARKLE_TESTS_ROOT}/common/helpers")
set(SPARKLE_TESTS_RESOURCES_DIR "${SPARKLE_TESTS_ROOT}/resources")

function(sparkle_add_test_metadata target module_label prefix)
    set_target_properties(${target} PROPERTIES
        SPARKLE_TEST_MODULE_LABEL "${module_label}"
        SPARKLE_TEST_PREFIX "${prefix}"
    )
endfunction()

function(sparkle_discover_category target prefix filter labels)
    get_target_property(module_label ${target} SPARKLE_TEST_MODULE_LABEL)
    if(module_label)
        string(REGEX MATCH "^module-([a-z]+)-" _ "${module_label}")
        set(layer_label "layer-${CMAKE_MATCH_1}")
        if(CMAKE_MATCH_1 STREQUAL "test" OR CMAKE_MATCH_1 STREQUAL "public")
            set(layer_label "layer-support")
        endif()
        set(labels "${labels};${module_label};${layer_label}")
    endif()
    string(REPLACE ";" "\\;" escapedLabels "${labels}")
    gtest_discover_tests(${target}
        TEST_PREFIX "${prefix}."
        TEST_FILTER "${filter}"
        PROPERTIES LABELS "${escapedLabels}" ${ARGN}
    )
endfunction()

function(sparkle_add_core_test_suite target)
    cmake_parse_arguments(ARG "" "MODULE_LABEL;PREFIX" "SOURCES;LINKS" ${ARGN})
    add_executable(${target} ${ARG_SOURCES})
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE
        SPARKLE_TEST_RESULTS_DIR="${CMAKE_CURRENT_BINARY_DIR}/results"
        SPARKLE_VOXEL_SHAPES_DIR="${SPARKLE_TESTS_RESOURCES_DIR}/voxel/shapes"
    )
    if(WIN32)
        target_compile_definitions(${target} PRIVATE NOMINMAX)
    endif()
    target_include_directories(${target} PRIVATE
        ${SPARKLE_TESTS_HELPERS_DIR}
        ${SPARKLE_SOURCE_DIR}
    )
    target_link_libraries(${target} PRIVATE ${ARG_LINKS} GTest::gtest_main)
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        SPARKLE_TEST_DEPENDENCIES "${ARG_LINKS}"
    )
    sparkle_add_test_metadata(${target} "${ARG_MODULE_LABEL}" "${ARG_PREFIX}")
    set_property(GLOBAL APPEND PROPERTY SPARKLE_CORE_TEST_TARGETS "${target}")
endfunction()

function(sparkle_add_graphics_test_suite target)
    cmake_parse_arguments(ARG "NO_TEST_LIBRARY" "MAIN;MODULE_LABEL;PREFIX" "LINKS;SOURCES;INCLUDES" ${ARGN})
    if(ARG_MAIN)
        set(ARG_MAIN "${SPARKLE_TESTS_HELPERS_DIR}/${ARG_MAIN}")
    else()
        set(ARG_MAIN "${SPARKLE_TESTS_HELPERS_DIR}/main.cpp")
    endif()
    add_executable(${target}
        ${ARG_MAIN}
        ${ARG_SOURCES}
    )
    target_compile_features(${target} PRIVATE cxx_std_23)
    # Template-heavy graphics fixtures can exceed the COFF section limit in MSVC Debug.
    if(MSVC)
        target_compile_options(${target} PRIVATE /bigobj)
    endif()
    target_compile_definitions(${target} PRIVATE
        SPARKLE_VOXEL_SHAPES_DIR="${SPARKLE_TESTS_RESOURCES_DIR}/voxel/shapes"
        SPARKLE_TEST_RESOURCES_DIR="${SPARKLE_TESTS_RESOURCES_DIR}"
        SPARKLE_TEST_RESULTS_DIR="${CMAKE_CURRENT_BINARY_DIR}/results"
    )
    if(WIN32)
        target_compile_definitions(${target} PRIVATE NOMINMAX)
    endif()
    if(ARG_NO_TEST_LIBRARY)
        target_link_libraries(${target}
            PRIVATE
                ${ARG_LINKS}
                GTest::gtest
        )
        set(test_dependency_modules "${ARG_LINKS}")
    else()
        target_link_libraries(${target}
            PRIVATE
                ${ARG_LINKS}
                Sparkle::TestLibrary
                GTest::gtest
        )
        # TestLibrary PUBLIC dependencies are not otherwise visible in the
        # module graph; include them so impact planning can stage them.
        set(test_dependency_modules
            "${ARG_LINKS}"
            sparkle_application_window
            sparkle_gpu_opengl
            sparkle_gpu_rendering
            sparkle_kernel_window
        )
    endif()
    if(UNIX AND NOT APPLE)
        target_link_libraries(${target} PRIVATE X11::X11)
    endif()
    target_include_directories(${target} PRIVATE
        ${Stb_INCLUDE_DIR}
        ${SPARKLE_TESTS_HELPERS_DIR}
        ${SPARKLE_TESTS_HELPERS_DIR}/rendering
        ${SPARKLE_TESTS_HELPERS_DIR}/rendering/engine
        ${SPARKLE_TESTS_HELPERS_DIR}/shadow_map
        ${SPARKLE_TESTS_HELPERS_DIR}/voxel
        ${SPARKLE_SOURCE_DIR}
        ${ARG_INCLUDES}
    )
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        SPARKLE_TEST_DEPENDENCIES "${test_dependency_modules}"
    )
    sparkle_add_test_metadata(${target} "${ARG_MODULE_LABEL}" "${ARG_PREFIX}")
    set_property(GLOBAL APPEND PROPERTY SPARKLE_GRAPHICS_TEST_TARGETS "${target}")
endfunction()


function(sparkle_discover_core_suite target)
    get_target_property(SPARKLE_TEST_MODULE_LABEL ${target} SPARKLE_TEST_MODULE_LABEL)
    get_target_property(SPARKLE_TEST_PREFIX ${target} SPARKLE_TEST_PREFIX)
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

    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${repeatConcurrency}" "Core;Stress;RepeatConcurrency")
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${repeatRandomized}" "Core;Stress;Randomized;RepeatRandomized")
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${randomizedScheduler}" "Core;Stress;Randomized")
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${stressSuites}-${repeatConcurrency}:${repeatRandomized}:${randomizedScheduler}" "Core;Stress")
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${memorySuites}" "Core;MemorySafety")
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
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
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${routineRaceCases}" "Core;Stress;MemorySafety;RepeatConcurrency" TIMEOUT 120 RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${routineRandomCases}" "Core;Stress;MemorySafety;Randomized;RepeatRandomized" TIMEOUT 120 RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${routineStressSuites}-${routineRaceCases}:${routineRandomCases}" "Core;Stress;MemorySafety" TIMEOUT 120 RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${routineSuites}" "Core;Fast;MemorySafety" TIMEOUT 30)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${voxelPerformance}" "Core;Performance;Benchmark;Randomized" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "RaycastBenchmark.SparsePerformanceRegression" "Core;Performance;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${benchmarkSuites}-${voxelPerformance}:RaycastBenchmark.SparsePerformanceRegression" "Core;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "*-${stressSuites}:${memorySuites}:${lifecycleCases}:${benchmarkSuites}:${routineSuites}:${routineStressSuites}" "Core;Fast")
endfunction()

function(sparkle_discover_graphics_suite target)
    string(JOIN ":" cpuSuites
        "ShadowProjectionTest.*"
        "EventTest.*"
        "MouseMovedEventTest.*"
        "EventDispatcherTest.*"
        "InputStateTest.*"
        "FocusModeTest.*"
        "UpdatableByDeviceTraitTest.*"
        "KeyboardTest.*"
        "MouseTest.*"
    )
    set(cpuGolden "PerlinNoiseGolden.*")

    string(JOIN ":" goldenSuites
        "BiomeWorldGolden.*"
        "BiomeWorldShadowDiagnostics.*"
        "ShadowRenderingGolden.*"
        "VoxelForwardLightingGolden.*"
        "ArticulatedVoxelLightingGolden.*"
        "*/ArticulatedVoxelLightingGolden.*"
        "VoxelTransparencyGolden.*"
        "VoxelTransparencyWindowGolden.*"
        "VoxelViewMaterialGoldenTest.*"
        "VoxelRendererGoldenTest.*"
        "VoxelChunkGoldenTest.*"
        "VoxelShapeGoldenTest.*"
        "*/VoxelShapeGoldenTest.*"
        "VoxelArrangementGoldenTest.*"
        "*/VoxelArrangementGoldenTest.*"
        "VoxelCharacterGoldenTest.*"
        "*/VoxelCharacterGoldenTest.*"
        "VoxelRoomGoldenTest.*"
        "*/VoxelRoomGoldenTest.*"
        "WidgetGoldenRenderTest.*"
        "WidgetGoldenRenderStateTest.*"
        "Object3DGoldenTest.*"
        "*/Object3DGoldenTest.*"
        "EngineViewModel3DRoomGoldenTest.*"
        "EngineViewFirstImageTest.*"
        "*/EngineViewFirstImageTest.*"
        "*/ColliderGoldenTest.*"
        "ColliderArticulationGoldenTest.*"
        "ColliderMeshGoldenTest.*"
        "RaycastGoldenTest.*"
        "ShapeCastGoldenTest.*"
        "PhysicsMotionGoldenTest.*"
    )

    string(JOIN ":" cpuPerformance
        "ShadowProjectionPerformance.Randomized128CastersHardBudget"
    )
    string(JOIN ":" graphicsPerformance
        "ShadowRenderingPerformance.MovingDynamicCasterReusesStaticCascades"
        "BiomeWorldPerformance.DirectionalCascadeDepthRebuildAndCacheHardBudget"
    )
    string(JOIN ":" benchmarkSuites
        "ShadowProjectionPerformance.*"
        "ShadowRenderingPerformance.*"
        "BiomeWorldPerformance.*"
    )
    set(performanceCases "${cpuPerformance}:${graphicsPerformance}")
    get_target_property(SPARKLE_TEST_PREFIX ${target} SPARKLE_TEST_PREFIX)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${cpuSuites}" "Graphics;CPU;Fast")
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${cpuGolden}" "Graphics;CPU;Golden" RESOURCE_LOCK SparkleGraphics)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${goldenSuites}" "Graphics;Golden" RESOURCE_LOCK SparkleGraphics)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${cpuPerformance}" "Graphics;CPU;Performance;Randomized" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${graphicsPerformance}" "Graphics;Performance" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "${benchmarkSuites}-${performanceCases}" "Graphics;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${target} ${SPARKLE_TEST_PREFIX}
        "*-${cpuSuites}:${cpuGolden}:${goldenSuites}:${benchmarkSuites}"
        "Graphics;Functional" RESOURCE_LOCK SparkleGraphics)
endfunction()

add_subdirectory(core)
add_subdirectory(engine)
if(SPARKLE_BUILD_GRAPHICS)
    add_subdirectory(kernel)
    add_subdirectory(application)
    add_subdirectory(gpu)
    add_subdirectory(ui)
endif()
add_subdirectory(support)

add_custom_target(SparkleAllTests)
set(SPARKLE_LAYER_TEST_TARGETS SparkleCoreTests SparkleEngineTests)
if(SPARKLE_BUILD_GRAPHICS)
    list(APPEND SPARKLE_LAYER_TEST_TARGETS
        SparkleKernelTests
        SparkleGpuTests
        SparkleApplicationTests
        SparkleUiTests
        SparkleSupportTests
    )
endif()
add_dependencies(SparkleAllTests ${SPARKLE_LAYER_TEST_TARGETS} SparklePublicHeaderChecks)
