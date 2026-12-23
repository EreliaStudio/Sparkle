find_package(GTest REQUIRED)

include(GoogleTest)

set(SPARKLE_BASE_TEST_SOURCES
    "Unit/base/concept_test.cpp"
    "Unit/file_utils_test.cpp"
)

set(SPARKLE_TYPE_TEST_SOURCES
    "Unit/type/activation_status_test.cpp"
    "Unit/type/alignment_test.cpp"
    "Unit/type/color_test.cpp"
    "Unit/type/orientation_test.cpp"
    "Unit/type/uuid_test.cpp"
)

set(SPARKLE_CONTRACT_TEST_SOURCES
    "Unit/contract/contract_provider_test.cpp"
    "Unit/contract/life_cycle_test.cpp"
)

set(SPARKLE_CONTAINER_TEST_SOURCES
    "Stress/container/double_buffer_test.cpp"
    "Unit/container/byte_view_test.cpp"
    "Unit/container/cached_data_test.cpp"
    "Unit/container/capacity_pool_test.cpp"
    "Unit/container/data_model_test.cpp"
    "Unit/container/flags_test.cpp"
    "Unit/container/histogram_test.cpp"
    "Unit/container/json/json_catalog_test.cpp"
    "Unit/container/json/json_loader_test.cpp"
    "Unit/container/json/json_reader_test.cpp"
    "Unit/container/json/json_value_test.cpp"
    "Unit/container/polymorphic_container_test.cpp"
    "Unit/container/pool_life_cycle_test.cpp"
    "Unit/container/pool_test.cpp"
    "Unit/container/priority_queue_test.cpp"
    "Unit/container/protected_data_test.cpp"
    "Unit/container/rolling_statistic_test.cpp"
    "Unit/container/thread_safe_collection_test.cpp"
    "Unit/container/thread_safe_fifo_test.cpp"
    "Unit/container/thread_safe_queue_test.cpp"
    "Unit/container/thread_safe_set_test.cpp"
    "Unit/container/thread_safe_slot_test.cpp"
)

set(SPARKLE_MATH_TEST_SOURCES
    "Unit/math/matrix_test.cpp"
    "Unit/math/perlin_test.cpp"
    "Unit/math/quaternion_test.cpp"
    "Unit/math/rect2d_test.cpp"
    "Unit/math/vector2_test.cpp"
    "Unit/math/vector3_test.cpp"
    "Unit/math/vector4_test.cpp"
)

set(SPARKLE_DESIGN_PATTERN_TEST_SOURCES
    "Stress/design_pattern/publishable_extended_test.cpp"
    "Unit/design_pattern/memento_bytes_test.cpp"
    "Unit/design_pattern/publishable_contract_test.cpp"
    "Unit/design_pattern/publishable_test.cpp"
    "Unit/design_pattern/singleton_test.cpp"
    "Unit/design_pattern/trait/activable_trait_test.cpp"
    "Unit/design_pattern/trait/geometry_state_trait_test.cpp"
    "Unit/design_pattern/trait/inherence_child_edition_test.cpp"
    "Unit/design_pattern/trait/inherence_trait_test.cpp"
    "Unit/design_pattern/trait/name_trait_test.cpp"
    "Unit/design_pattern/trait/query_source_trait_test.cpp"
    "Unit/design_pattern/trait/resizeable_trait_test.cpp"
    "Unit/design_pattern/trait/statefull_trait_test.cpp"
    "Unit/design_pattern/trait/updatable_trait_test.cpp"
    "Unit/design_pattern/trait/versioned_trait_test.cpp"
)

set(SPARKLE_RUNTIME_TEST_SOURCES
    "Unit/runtime/exception_test.cpp"
    "Unit/runtime/logger_output_test.cpp"
    "Unit/runtime/logger_stream_test.cpp"
    "Unit/runtime/logger_test.cpp"
    "Unit/runtime/profiler_test.cpp"
    "Unit/runtime/timer_test.cpp"
    "Unit/runtime/update_context_test.cpp"
)

set(SPARKLE_GEOMETRY_TEST_SOURCES
    "Performance/geometry/bvh_benchmark.cpp"
    "Performance/geometry/mesh_bvh_benchmark.cpp"
    "Unit/geometry/axis_aligned_box_test.cpp"
    "Unit/geometry/bvh_test.cpp"
    "Unit/geometry/camera_3d_test.cpp"
    "Unit/geometry/geometric_mesh_test.cpp"
    "Unit/geometry/grid_2d_test.cpp"
    "Unit/geometry/mesh_optimizer_test.cpp"
    "Unit/geometry/mesh_test.cpp"
    "Unit/geometry/ray_test.cpp"
)

set(SPARKLE_PRIMITIVE3D_TEST_SOURCES
    "Unit/geometry/primitive3d_mesh_test.cpp"
    "Unit/geometry/primitive_geometry_mesh_test.cpp"
)

set(SPARKLE_ASSET_TEST_SOURCES
    "Unit/asset/asset_manager_test.cpp"
)

set(SPARKLE_SYSTEM_TEST_SOURCES
    "Unit/system/argument_parser_test.cpp"
    "Unit/system/command_parser_test.cpp"
    "Unit/system/translator_test.cpp"
)

set(SPARKLE_THREADING_TEST_SOURCES
    "Stress/threading/worker_pool_routine_stress_test.cpp"
    "Unit/threading/task_group_test.cpp"
    "Unit/threading/task_test.cpp"
    "Unit/threading/task_worker_pool_test.cpp"
    "Unit/threading/worker_pool_routine_test.cpp"
)

set(SPARKLE_NETWORK_TEST_SOURCES
    "Integration/network/client_session_integration_test.cpp"
    "Integration/network/handshake_integration_test.cpp"
    "Integration/network/message_dispatcher_integration_test.cpp"
    "Integration/network/network_backend_parity_test.cpp"
    "Integration/network/network_concurrency_test.cpp"
    "Integration/network/network_integration_test.cpp"
    "Integration/network/network_paged_integration_test.cpp"
    "Integration/network/node_router_integration_test.cpp"
    "Integration/network/remote_node_integration_test.cpp"
    "Integration/network/server_transfer_integration_test.cpp"
    "MemorySafety/network/network_memory_safety_test.cpp"
    "Stress/network/network_stress_test.cpp"
    "Unit/network/acknowledgment_deadlines_test.cpp"
    "Unit/network/byte_stream_test.cpp"
    "Unit/network/client_test.cpp"
    "Unit/network/command_budget_test.cpp"
    "Unit/network/connection.cpp"
    "Unit/network/connection_id_allocator.cpp"
    "Unit/network/handshake_test.cpp"
    "Unit/network/local_node_test.cpp"
    "Unit/network/message_bytestream_test.cpp"
    "Unit/network/message_connection_id.cpp"
    "Unit/network/message_dispatcher_test.cpp"
    "Unit/network/message_serializable_test.cpp"
    "Unit/network/message_test.cpp"
    "Unit/network/network_exception_reporting_test.cpp"
    "Unit/network/node_router_test.cpp"
    "Unit/network/outgoing_reservation_test.cpp"
    "Unit/network/page_failure_limiter_test.cpp"
    "Unit/network/page_reassembler_test.cpp"
    "Unit/network/page_scheduler_test.cpp"
    "Unit/network/reassembly_budget_test.cpp"
    "Unit/network/server_handshake_test.cpp"
    "Unit/network/server_send_admission_test.cpp"
    "Unit/network/server_send_batch_test.cpp"
    "Unit/network/server_test.cpp"
    "Unit/network/transfer_reception_test.cpp"
    "Unit/network/transfer_response_test.cpp"
    "Unit/network/transfer_sender_test.cpp"
    "Unit/network/transfer_test.cpp"
    "Unit/network/transport_limits_test.cpp"
)

set(SPARKLE_SIMULATION_CORE_TEST_SOURCES
    "Unit/simulation/contextualizable_trait_test.cpp"
    "Unit/simulation/entity_attachment_collection_test.cpp"
    "Unit/simulation/entity_attachment_test.cpp"
    "Unit/simulation/entity_category_test.cpp"
    "Unit/simulation/query_test.cpp"
    "Unit/simulation/registry_query_test.cpp"
    "Unit/simulation/registry_test.cpp"
    "Unit/simulation/system_uniqueness_test.cpp"
    "Unit/simulation/threading/void_task_test.cpp"
)

set(SPARKLE_SIMULATION2D_TEST_SOURCES
    "Unit/simulation/transform2d_test.cpp"
)

set(SPARKLE_SIMULATION3D_TEST_SOURCES
    "Integration/simulation/client_entity_hierarchy_test.cpp"
    "Integration/simulation/entity_hierarchy_integration_test.cpp"
    "Integration/simulation/publishable_entity_test.cpp"
    "Integration/simulation/server_entity_hierarchy_test.cpp"
    "MemorySafety/simulation/server_entity_hierarchy_tracking_test.cpp"
    "Unit/simulation/entity3d_test.cpp"
    "Unit/simulation/entity_life_cycle_test.cpp"
    "Unit/simulation/geometry/mesh_filter_test.cpp"
    "Unit/simulation/transform3d_test.cpp"
)

set(SPARKLE_MODEL3D_TEST_SOURCES
    "Unit/simulation/model3d/animator_test.cpp"
    "Unit/simulation/model3d/blueprint_element_test.cpp"
    "Unit/simulation/model3d/blueprint_test.cpp"
    "Unit/simulation/model3d/object_base_test.cpp"
)

set(SPARKLE_LIGHT_TEST_SOURCES
    "Unit/simulation/light_components_test.cpp"
    "Unit/simulation/light_prioritizer_test.cpp"
)

set(SPARKLE_COLLISION_TEST_SOURCES
    "Integration/simulation/angular_shape_cast_test.cpp"
    "Integration/simulation/mesh_only_shape_cast_test.cpp"
    "Integration/simulation/raycast_integration_test.cpp"
    "Integration/simulation/shape_cast_integration_test.cpp"
    "Integration/simulation/shape_cast_lifecycle_test.cpp"
    "Performance/simulation/collision/collider_lifecycle_benchmark.cpp"
    "Performance/simulation/collision/mesh_only_collision_benchmark.cpp"
    "Performance/simulation/collision/primitive_collider_benchmark.cpp"
    "Performance/simulation/collision/raycast_benchmark.cpp"
    "Performance/simulation/collision/shape_cast_benchmark.cpp"
    "Unit/simulation/collision/collider_group_test.cpp"
    "Unit/simulation/collision/collider_test.cpp"
    "Unit/simulation/collision/composite_collider_test.cpp"
    "Unit/simulation/collision/contact_math_test.cpp"
    "Unit/simulation/collision/discrete_contact_regression_test.cpp"
    "Unit/simulation/collision/mesh_contact_test.cpp"
    "Unit/simulation/collision/mesh_only_geometry_cast_test.cpp"
    "Unit/simulation/collision/model_3d_collider_test.cpp"
    "Unit/simulation/collision/penetration_solver_test.cpp"
    "Unit/simulation/collision/primitive_collider_test.cpp"
    "Unit/simulation/collision/raycast_geometry_test.cpp"
    "Unit/simulation/collision/raycast_test.cpp"
    "Unit/simulation/collision/shape_cast_properties_test.cpp"
    "Unit/simulation/collision/shape_cast_test.cpp"
    "Unit/simulation/geometry/mesh_bvh_test.cpp"
    "Unit/simulation/geometry/mesh_intersection_test.cpp"
)

set(SPARKLE_PHYSICS_TEST_SOURCES
    "Integration/simulation/capsule_voxel_integration_test.cpp"
    "Integration/simulation/collider_trigger_test.cpp"
    "Integration/simulation/penetration_integration_test.cpp"
    "Integration/simulation/physics_motion_test.cpp"
    "Integration/simulation/world/chunk_collision_system_test.cpp"
    "Performance/simulation/collision/capsule_voxel_benchmark.cpp"
    "Performance/simulation/collision/collider_trigger_benchmark.cpp"
    "Performance/simulation/collision/mesh_pair_benchmark.cpp"
    "Performance/simulation/collision/physics_motion_benchmark.cpp"
)

set(SPARKLE_VOXEL_TEST_SOURCES
    "Integration/simulation/voxel/voxel_json_fixtures_test.cpp"
    "Integration/simulation/voxel/voxel_packed_file_test.cpp"
    "Integration/simulation/voxel/voxel_registry_json_test.cpp"
    "Integration/simulation/voxel/voxel_volume_stream_test.cpp"
    "Unit/simulation/voxel/mesher_test.cpp"
    "Unit/simulation/voxel/occlusion.cpp"
    "Unit/simulation/voxel/prefab_test.cpp"
    "Unit/simulation/voxel/voxel_foundations_test.cpp"
    "Unit/simulation/voxel/voxel_occlusion_fixtures_test.cpp"
    "Unit/simulation/voxel/voxel_volume_test.cpp"
)

set(SPARKLE_WORLD_TEST_SOURCES
    "Integration/simulation/voxel/biome_generator_test.cpp"
    "Integration/simulation/world/simulation_multiobserver_integration_test.cpp"
    "Integration/simulation/world/surface_generation_test.cpp"
    "Integration/simulation/world/voxel_chunk_test.cpp"
    "Integration/simulation/world/world_streaming_system_test.cpp"
    "Performance/simulation/voxel/biome_generation_benchmark.cpp"
    "Performance/simulation/voxel/chunk_mesher_performance_test.cpp"
    "Unit/simulation/voxel/prefab_distribution_test.cpp"
    "Unit/simulation/world/biome_test.cpp"
    "Unit/simulation/world/chunk_collection_test.cpp"
    "Unit/simulation/world/chunk_coordinate_test.cpp"
    "Unit/simulation/world/chunk_requester_test.cpp"
    "Unit/simulation/world/chunk_test.cpp"
    "Unit/simulation/world/generator_dependencies_test.cpp"
    "Unit/simulation/world/generator_test.cpp"
    "Unit/simulation/world/world_observer_test.cpp"
)

set(SPARKLE_SIMULATION_RUNTIME_TEST_SOURCES
    "Integration/simulation/engine_services_test.cpp"
    "Integration/simulation/simulation_test.cpp"
)

set(SPARKLE_CORE_BASE_TEST_SOURCES
    ${SPARKLE_BASE_TEST_SOURCES}
    ${SPARKLE_TYPE_TEST_SOURCES}
    ${SPARKLE_CONTRACT_TEST_SOURCES}
    "Unit/base/focus_mode_test.cpp"
)

function(sparkle_add_core_test_suite target)
    cmake_parse_arguments(ARG "" "MODULE_LABEL;PREFIX" "SOURCES;LINKS" ${ARGN})
    add_executable(${target} ${ARG_SOURCES})
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE
        SPARKLE_TEST_RESULTS_DIR="${CMAKE_CURRENT_BINARY_DIR}/results"
        SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/voxel/shapes"
    )
    if(WIN32)
        target_compile_definitions(${target} PRIVATE NOMINMAX)
    endif()
    target_include_directories(${target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers
        ${SPARKLE_SOURCE_DIR}
    )
    target_link_libraries(${target} PRIVATE ${ARG_LINKS} GTest::gtest_main)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    sparkle_add_test_metadata(${target} "${ARG_MODULE_LABEL}" "${ARG_PREFIX}")
endfunction()

sparkle_add_core_test_suite(sparkle_tests_core_base
    MODULE_LABEL module-core-base
    PREFIX Core.Base
    SOURCES ${SPARKLE_CORE_BASE_TEST_SOURCES}
    LINKS sparkle::core::base
)
sparkle_add_core_test_suite(sparkle_tests_core_container
    MODULE_LABEL module-core-container
    PREFIX Core.Container
    SOURCES ${SPARKLE_CONTAINER_TEST_SOURCES}
    LINKS sparkle::core::container sparkle::core::base
)
sparkle_add_core_test_suite(sparkle_tests_core_math
    MODULE_LABEL module-core-math
    PREFIX Core.Math
    SOURCES ${SPARKLE_MATH_TEST_SOURCES}
    LINKS sparkle::core::math
)
sparkle_add_core_test_suite(sparkle_tests_core_patterns
    MODULE_LABEL module-core-patterns
    PREFIX Core.Patterns
    SOURCES ${SPARKLE_DESIGN_PATTERN_TEST_SOURCES}
    LINKS sparkle::core::patterns sparkle::core::runtime
)
sparkle_add_core_test_suite(sparkle_tests_core_runtime
    MODULE_LABEL module-core-runtime
    PREFIX Core.Runtime
    SOURCES ${SPARKLE_RUNTIME_TEST_SOURCES}
    LINKS sparkle::core::runtime
)
sparkle_add_core_test_suite(sparkle_tests_core_geometry
    MODULE_LABEL module-core-geometry
    PREFIX Core.Geometry
    SOURCES ${SPARKLE_GEOMETRY_TEST_SOURCES} ${SPARKLE_PRIMITIVE3D_TEST_SOURCES}
    LINKS sparkle::core::geometry
)
sparkle_add_core_test_suite(sparkle_tests_core_asset
    MODULE_LABEL module-core-asset
    PREFIX Core.Asset
    SOURCES ${SPARKLE_ASSET_TEST_SOURCES}
    LINKS sparkle::core::asset
)
sparkle_add_core_test_suite(sparkle_tests_core_cli
    MODULE_LABEL module-core-cli
    PREFIX Core.Cli
    SOURCES ${SPARKLE_SYSTEM_TEST_SOURCES}
    LINKS sparkle::core::cli sparkle::core::base
)
sparkle_add_core_test_suite(sparkle_tests_core_threading
    MODULE_LABEL module-core-threading
    PREFIX Core.Threading
    SOURCES ${SPARKLE_THREADING_TEST_SOURCES}
    LINKS sparkle::core::threading
)
sparkle_add_core_test_suite(sparkle_tests_engine_network
    MODULE_LABEL module-engine-network
    PREFIX Engine.Network
    SOURCES ${SPARKLE_NETWORK_TEST_SOURCES}
    LINKS sparkle::engine::network
)
sparkle_add_core_test_suite(sparkle_tests_engine_ecs
    MODULE_LABEL module-engine-ecs
    PREFIX Engine.Ecs
    SOURCES ${SPARKLE_SIMULATION_CORE_TEST_SOURCES}
    LINKS sparkle::engine::ecs sparkle::engine::runtime
)
sparkle_add_core_test_suite(sparkle_tests_engine_ecs2d
    MODULE_LABEL module-engine-ecs2d
    PREFIX Engine.Ecs2d
    SOURCES ${SPARKLE_SIMULATION2D_TEST_SOURCES}
    LINKS sparkle::engine::ecs2d
)
sparkle_add_core_test_suite(sparkle_tests_engine_ecs3d
    MODULE_LABEL module-engine-ecs3d
    PREFIX Engine.Ecs3d
    SOURCES ${SPARKLE_SIMULATION3D_TEST_SOURCES}
    LINKS sparkle::engine::ecs3d sparkle::engine::ecs2d sparkle::engine::runtime
)
sparkle_add_core_test_suite(sparkle_tests_engine_model3d
    MODULE_LABEL module-engine-model3d
    PREFIX Engine.Model3d
    SOURCES ${SPARKLE_MODEL3D_TEST_SOURCES}
    LINKS sparkle::engine::model3d
)
sparkle_add_core_test_suite(sparkle_tests_engine_light
    MODULE_LABEL module-engine-light
    PREFIX Engine.Light
    SOURCES ${SPARKLE_LIGHT_TEST_SOURCES}
    LINKS sparkle::engine::light sparkle::engine::runtime
)
sparkle_add_core_test_suite(sparkle_tests_engine_collision
    MODULE_LABEL module-engine-collision
    PREFIX Engine.Collision
    SOURCES ${SPARKLE_COLLISION_TEST_SOURCES}
    LINKS sparkle::engine::collision sparkle::engine::voxel sparkle::core::geometry sparkle::engine::runtime
)
sparkle_add_core_test_suite(sparkle_tests_engine_physics
    MODULE_LABEL module-engine-physics
    PREFIX Engine.Physics
    SOURCES ${SPARKLE_PHYSICS_TEST_SOURCES}
    LINKS sparkle::engine::physics sparkle::engine::world sparkle::core::geometry sparkle::engine::runtime
)
sparkle_add_core_test_suite(sparkle_tests_engine_voxel
    MODULE_LABEL module-engine-voxel
    PREFIX Engine.Voxel
    SOURCES ${SPARKLE_VOXEL_TEST_SOURCES}
    LINKS sparkle::engine::voxel
)
sparkle_add_core_test_suite(sparkle_tests_engine_world
    MODULE_LABEL module-engine-world
    PREFIX Engine.World
    SOURCES ${SPARKLE_WORLD_TEST_SOURCES}
    LINKS sparkle::engine::world sparkle::engine::runtime
)
sparkle_add_core_test_suite(sparkle_tests_engine_runtime
    MODULE_LABEL module-engine-runtime
    PREFIX Engine.Runtime
    SOURCES ${SPARKLE_SIMULATION_RUNTIME_TEST_SOURCES}
    LINKS sparkle::engine::runtime sparkle::core::geometry
)

set(SPARKLE_CORE_FAMILY_TEST_TARGETS
    sparkle_tests_core_base
    sparkle_tests_core_container
    sparkle_tests_core_math
    sparkle_tests_core_patterns
    sparkle_tests_core_runtime
    sparkle_tests_core_geometry
    sparkle_tests_core_asset
    sparkle_tests_core_cli
    sparkle_tests_core_threading
)
set(SPARKLE_SIMULATION_TEST_TARGETS
    sparkle_tests_engine_ecs
    sparkle_tests_engine_ecs2d
    sparkle_tests_engine_ecs3d
    sparkle_tests_engine_model3d
    sparkle_tests_engine_light
    sparkle_tests_engine_collision
    sparkle_tests_engine_physics
    sparkle_tests_engine_voxel
    sparkle_tests_engine_world
    sparkle_tests_engine_runtime
)
set(SPARKLE_HEADLESS_TEST_TARGETS
    ${SPARKLE_CORE_FAMILY_TEST_TARGETS}
    sparkle_tests_engine_network
    ${SPARKLE_SIMULATION_TEST_TARGETS}
)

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

foreach(SPARKLE_TEST_TARGET IN LISTS SPARKLE_HEADLESS_TEST_TARGETS)
    sparkle_discover_core_suite(${SPARKLE_TEST_TARGET})
endforeach()

# Separate executable: allocation interception must never affect timing or regular TUs.
add_executable(SparkleBVHMemoryBenchmark
    BenchmarkInstrumentation/bvh_memory_benchmark.cpp
)
target_compile_features(SparkleBVHMemoryBenchmark PRIVATE cxx_std_23)
target_link_libraries(SparkleBVHMemoryBenchmark PRIVATE sparkle::engine::collision sparkle::engine::runtime sparkle::core::geometry GTest::gtest_main)
set_target_properties(SparkleBVHMemoryBenchmark PROPERTIES CXX_EXTENSIONS OFF)
if(WIN32)
    target_compile_definitions(SparkleBVHMemoryBenchmark PRIVATE NOMINMAX)
endif()
sparkle_add_test_metadata(SparkleBVHMemoryBenchmark module-engine-collision Engine.Collision)
sparkle_discover_category(SparkleBVHMemoryBenchmark Engine.Collision
    "BVHMemoryBenchmark.*:ColliderLifecycleMemoryBenchmark.*:ShapeCastMemoryBenchmark.*" "Core;Benchmark" RUN_SERIAL TRUE TIMEOUT 120)
add_dependencies(sparkle_tests_engine_collision SparkleBVHMemoryBenchmark)

add_custom_target(SparkleCoreTestSuites DEPENDS ${SPARKLE_CORE_FAMILY_TEST_TARGETS})
add_custom_target(SparkleNetworkTestSuites DEPENDS sparkle_tests_engine_network)
add_custom_target(SparkleSimulationTestSuites
    DEPENDS
        SparkleCoreTestSuites
        SparkleNetworkTestSuites
        ${SPARKLE_SIMULATION_TEST_TARGETS}
        SparkleBVHMemoryBenchmark
)

add_custom_target(SparkleCoreTests DEPENDS ${SPARKLE_CORE_FAMILY_TEST_TARGETS})
add_custom_target(SparkleEngineTests
    DEPENDS
        sparkle_tests_engine_network
        ${SPARKLE_SIMULATION_TEST_TARGETS}
        SparkleBVHMemoryBenchmark
)
