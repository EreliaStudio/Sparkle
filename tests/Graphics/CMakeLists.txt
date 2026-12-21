find_package(GTest REQUIRED)
find_package(Stb REQUIRED)

include(GoogleTest)

file(GLOB_RECURSE SPARKLE_GRAPHICS_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Native/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Stress/*.cpp"
)
set(SPARKLE_CLIPBOARD_TEST_SOURCE
    ${CMAKE_CURRENT_SOURCE_DIR}/Native/core/clipboard_test.cpp
)
list(REMOVE_ITEM SPARKLE_GRAPHICS_TEST_SOURCES ${SPARKLE_CLIPBOARD_TEST_SOURCE})
file(GLOB_RECURSE SPARKLE_TEST_LIBRARY_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../SparkleTestLibrary/tests/*.cpp"
)
list(APPEND SPARKLE_TEST_LIBRARY_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/graphics/opengl/open_gl_test_context_test.cpp"
)

# Application layer tests.
file(GLOB_RECURSE SPARKLE_APPLICATION_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/input/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/design_pattern/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/core/application/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Native/core/*.cpp"
)
list(REMOVE_ITEM SPARKLE_APPLICATION_TEST_SOURCES ${SPARKLE_CLIPBOARD_TEST_SOURCE})
list(APPEND SPARKLE_APPLICATION_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/type/focus_mode_test.cpp"
)

# Widget layer tests (including render-command tests that use Widget::defaultStyle).
file(GLOB_RECURSE SPARKLE_WIDGET_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/ui/*.cpp"
)
list(REMOVE_ITEM SPARKLE_WIDGET_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/ui/widget/engine_widget_type_test.cpp"
)
list(APPEND SPARKLE_WIDGET_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/type/public_types_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/graphics/texture_resolution_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/draw_font_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/nine_slice_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/sprite_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/text_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/render_command_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/ui/widget/widget_render_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/ui/widget/widget_golden_render_test.cpp"
)

# GPU layer tests.
file(GLOB_RECURSE SPARKLE_GPU_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/graphics/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/geometry/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/graphics/opengl/*.cpp"
)
list(REMOVE_ITEM SPARKLE_GPU_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/graphics/texture_resolution_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/graphics/opengl/open_gl_test_context_test.cpp"
    # Uses MeshVertexLayout::voxel(), which is provided by the voxel rendering target.
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/geometry/mesh_buffer_binding_test.cpp"
)
file(GLOB SPARKLE_GPU_RENDERING_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/*.cpp"
)
list(REMOVE_ITEM SPARKLE_GPU_RENDERING_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/camera_uniform_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/draw_font_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/nine_slice_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/sprite_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/text_render_command_test.cpp"
)
list(APPEND SPARKLE_GPU_TEST_SOURCES
    ${SPARKLE_GPU_RENDERING_TEST_SOURCES}
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/render_to_framebuffer_command_test.cpp"
)

# Engine family tests: each executable links the graphical module it covers.
set(SPARKLE_ENGINE_LIGHTING_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/forward_lighting_gpu_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/light_channel_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/shadow_map/result_collection_test.cpp"
)
set(SPARKLE_ENGINE_SHADOW_MAP_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Performance/shadow_map/projection_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/shadow_map/point_budget_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/shadow_map/shadow_contributor_test.cpp"
)
set(SPARKLE_RENDERING_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_view_contributor_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_view_layers_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_view_lifecycle_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_view_order_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_view_pass_validation_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_view_snapshot_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/camera_uniform_render_command_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/engine/camera_component3d_cache_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/engine/camera_component3d_contract_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/engine/camera_component3d_test.cpp"
)
set(SPARKLE_MODEL3D_RENDERING_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/model3d/object_preview_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/model3d/object_test.cpp"
)
set(SPARKLE_VOXEL_RENDERING_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/shadow_map/rendering_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/biome_world_validation_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/chunk_rendering_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/perlin_noise_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/voxel_forward_lighting_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/voxel_renderer_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/voxel_scenes_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/voxel_transparency_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/voxel_view_material_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/voxel/voxel_window_transparency_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/geometry/mesh_buffer_binding_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/engine/skybox_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/voxel/voxel_palette_test.cpp"
)
set(SPARKLE_ENGINE_RUNTIME_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/collision/collider_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/collision/physics_motion_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/collision/raycast_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/collision/shape_cast_golden_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/engine_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/rendering/engine/engine_inheritance_contract_test.cpp"
)
set(SPARKLE_ENGINE_WIDGET_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Golden/rendering/engine/engine_view_first_image_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/rendering/engine/raycast_graphics_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/ui/widget/engine_widget_binding_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/ui/widget/engine_widget_integration_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/ui/widget/engine_widget_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Unit/ui/widget/engine_widget_type_test.cpp"
)

set(SPARKLE_GRAPHICS_ASSIGNED_TEST_SOURCES
    ${SPARKLE_APPLICATION_TEST_SOURCES}
    ${SPARKLE_GPU_TEST_SOURCES}
    ${SPARKLE_WIDGET_TEST_SOURCES}
    ${SPARKLE_CLIPBOARD_TEST_SOURCE}
    ${SPARKLE_ENGINE_LIGHTING_TEST_SOURCES}
    ${SPARKLE_ENGINE_SHADOW_MAP_TEST_SOURCES}
    ${SPARKLE_RENDERING_TEST_SOURCES}
    ${SPARKLE_MODEL3D_RENDERING_TEST_SOURCES}
    ${SPARKLE_VOXEL_RENDERING_TEST_SOURCES}
    ${SPARKLE_ENGINE_RUNTIME_TEST_SOURCES}
    ${SPARKLE_ENGINE_WIDGET_TEST_SOURCES}
    "${CMAKE_CURRENT_SOURCE_DIR}/Integration/graphics/opengl/open_gl_test_context_test.cpp"
)
set(SPARKLE_UNIQUE_ASSIGNED_TEST_SOURCES ${SPARKLE_GRAPHICS_ASSIGNED_TEST_SOURCES})
list(REMOVE_DUPLICATES SPARKLE_UNIQUE_ASSIGNED_TEST_SOURCES)
list(LENGTH SPARKLE_GRAPHICS_ASSIGNED_TEST_SOURCES SPARKLE_ASSIGNED_COUNT)
list(LENGTH SPARKLE_UNIQUE_ASSIGNED_TEST_SOURCES SPARKLE_UNIQUE_ASSIGNED_COUNT)
if(NOT SPARKLE_ASSIGNED_COUNT EQUAL SPARKLE_UNIQUE_ASSIGNED_COUNT)
    message(FATAL_ERROR "A Graphics test source is assigned to more than one family")
endif()
set(SPARKLE_UNASSIGNED_GRAPHICS_TEST_SOURCES ${SPARKLE_GRAPHICS_TEST_SOURCES})
list(REMOVE_ITEM SPARKLE_UNASSIGNED_GRAPHICS_TEST_SOURCES ${SPARKLE_GRAPHICS_ASSIGNED_TEST_SOURCES})
if(SPARKLE_UNASSIGNED_GRAPHICS_TEST_SOURCES)
    message(FATAL_ERROR "Unassigned Graphics test sources: ${SPARKLE_UNASSIGNED_GRAPHICS_TEST_SOURCES}")
endif()

function(sparkle_add_graphics_test_suite target)
    cmake_parse_arguments(ARG "" "" "LINKS;SOURCES" ${ARGN})
    add_executable(${target}
        helpers/main.cpp
        ${ARG_SOURCES}
    )
    target_compile_features(${target} PRIVATE cxx_std_23)
    # Template-heavy graphics fixtures can exceed the COFF section limit in MSVC Debug.
    if(MSVC)
        target_compile_options(${target} PRIVATE /bigobj)
    endif()
    target_compile_definitions(${target} PRIVATE
        SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../Core/resources/voxel/shapes"
        SPARKLE_TEST_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources"
        SPARKLE_TEST_RESULTS_DIR="${CMAKE_CURRENT_BINARY_DIR}/results"
    )
    target_link_libraries(${target}
        PRIVATE
            ${ARG_LINKS}
            Sparkle::TestLibrary
            GTest::gtest
    )
    target_include_directories(${target} PRIVATE
        ${Stb_INCLUDE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/rendering
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/rendering/engine
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/shadow_map
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/voxel
    )
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
endfunction()

set(SPARKLE_ENGINE_TEST_TARGETS
    SparkleEngineLightingTestSuite
    SparkleEngineShadowMapTestSuite
    SparkleRenderingTestSuite
    SparkleModel3DRenderingTestSuite
    SparkleVoxelRenderingTestSuite
    SparkleEngineRuntimeTestSuite
    SparkleEngineWidgetTestSuite
)
set(SPARKLE_GRAPHICS_TEST_TARGETS
    SparkleApplicationTestSuite
    SparkleTestLibraryTestSuite
    SparkleGpuTestSuite
    SparkleWidgetTestSuite
    ${SPARKLE_ENGINE_TEST_TARGETS}
)

sparkle_add_graphics_test_suite(SparkleApplicationTestSuite
    LINKS sparkle::application
    SOURCES ${SPARKLE_APPLICATION_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleTestLibraryTestSuite
    SOURCES ${SPARKLE_TEST_LIBRARY_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleGpuTestSuite
    LINKS sparkle::gpu sparkle::application
    SOURCES ${SPARKLE_GPU_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleWidgetTestSuite
    LINKS sparkle::widget
    SOURCES ${SPARKLE_WIDGET_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleEngineLightingTestSuite
    LINKS sparkle::engine_lighting sparkle::engine_runtime
    SOURCES ${SPARKLE_ENGINE_LIGHTING_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleEngineShadowMapTestSuite
    LINKS sparkle::engine_shadow_map sparkle::simulation_runtime
    SOURCES ${SPARKLE_ENGINE_SHADOW_MAP_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleRenderingTestSuite
    LINKS sparkle::rendering sparkle::engine_runtime
    SOURCES ${SPARKLE_RENDERING_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleModel3DRenderingTestSuite
    LINKS
        sparkle::model3d_rendering
        sparkle::voxel_rendering
        sparkle::collision
        sparkle::engine_widget
    SOURCES ${SPARKLE_MODEL3D_RENDERING_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleVoxelRenderingTestSuite
    LINKS sparkle::voxel_rendering sparkle::engine_widget
    SOURCES ${SPARKLE_VOXEL_RENDERING_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleEngineRuntimeTestSuite
    LINKS
        sparkle::engine_runtime
        sparkle::widget
        sparkle::physics
        sparkle::world
    SOURCES ${SPARKLE_ENGINE_RUNTIME_TEST_SOURCES}
)
sparkle_add_graphics_test_suite(SparkleEngineWidgetTestSuite
    LINKS sparkle::engine_widget
    SOURCES ${SPARKLE_ENGINE_WIDGET_TEST_SOURCES}
)

if(WIN32)
    add_executable(SparkleClipboardTestSuite
        ${SPARKLE_CLIPBOARD_TEST_SOURCE}
        helpers/clipboard_test_main.cpp
    )
    target_compile_features(SparkleClipboardTestSuite PRIVATE cxx_std_23)
    target_include_directories(SparkleClipboardTestSuite PRIVATE
        ${PROJECT_SOURCE_DIR}/src
    )
    target_link_libraries(SparkleClipboardTestSuite
        PRIVATE
            sparkle::application
            GTest::gtest
            user32
    )
    set_target_properties(SparkleClipboardTestSuite PROPERTIES CXX_EXTENSIONS OFF)
    add_dependencies(SparkleApplicationTestSuite SparkleClipboardTestSuite)
    gtest_discover_tests(SparkleClipboardTestSuite
        TEST_PREFIX "Graphics.Native."
        PROPERTIES
            LABELS "Graphics\;Native"
            RUN_SERIAL TRUE
    )
endif()

add_custom_target(SparkleGraphicsTestSuites DEPENDS ${SPARKLE_GRAPHICS_TEST_TARGETS})
if(WIN32)
    add_dependencies(SparkleGraphicsTestSuites SparkleClipboardTestSuite)
endif()

# Only audited context-free suites enter the parallel CPU partition.
# New or unaudited Graphics tests remain in the conservative serial partition.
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
    "ChunkColliderGoldenTest.*"
    "ChunkColliderShapeCastGoldenTest.*"
    "ChunkColliderRaycastGoldenTest.*"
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

foreach(SPARKLE_GRAPHICS_TEST_TARGET IN LISTS SPARKLE_GRAPHICS_TEST_TARGETS)
    if(SPARKLE_GRAPHICS_TEST_TARGET STREQUAL "SparkleApplicationTestSuite")
        set(SPARKLE_GRAPHICS_TEST_PREFIX "Graphics.Application")
    elseif(SPARKLE_GRAPHICS_TEST_TARGET STREQUAL "SparkleTestLibraryTestSuite")
        set(SPARKLE_GRAPHICS_TEST_PREFIX "Graphics.TestLibrary")
    elseif(SPARKLE_GRAPHICS_TEST_TARGET STREQUAL "SparkleGpuTestSuite")
        set(SPARKLE_GRAPHICS_TEST_PREFIX "Graphics.Gpu")
    elseif(SPARKLE_GRAPHICS_TEST_TARGET STREQUAL "SparkleWidgetTestSuite")
        set(SPARKLE_GRAPHICS_TEST_PREFIX "Graphics.Widget")
    else()
        set(SPARKLE_GRAPHICS_TEST_PREFIX "Graphics.Engine")
    endif()
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "${cpuSuites}" "Graphics;CPU;Fast")
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "${cpuGolden}" "Graphics;CPU;Golden" RESOURCE_LOCK SparkleGraphics)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "${goldenSuites}" "Graphics;Golden" RESOURCE_LOCK SparkleGraphics)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "${cpuPerformance}" "Graphics;CPU;Performance;Randomized" RUN_SERIAL TRUE)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "${graphicsPerformance}" "Graphics;Performance" RUN_SERIAL TRUE)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "${benchmarkSuites}-${performanceCases}" "Graphics;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_GRAPHICS_TEST_PREFIX}
        "*-${cpuSuites}:${cpuGolden}:${goldenSuites}:${benchmarkSuites}"
        "Graphics;Functional" RESOURCE_LOCK SparkleGraphics)
endforeach()

# Presentation-only executable: never discovered by CTest or included in coverage.
add_executable(SparkleBiomeShowcase EXCLUDE_FROM_ALL
    Showcase/voxel/biome_showcase.cpp
)
target_compile_features(SparkleBiomeShowcase PRIVATE cxx_std_23)
set_target_properties(SparkleBiomeShowcase PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(SparkleBiomeShowcase PRIVATE /bigobj)
endif()
target_compile_definitions(SparkleBiomeShowcase PRIVATE
    SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../Core/resources/voxel/shapes"
)
target_include_directories(SparkleBiomeShowcase PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/helpers/voxel
)
target_link_libraries(SparkleBiomeShowcase PRIVATE sparkle::sparkle Sparkle::TestLibrary)

# Interactive validation scene; not discovered by CTest or included in coverage.
add_executable(SparkleCharacterMovementShowcase
    Showcase/collision/character_movement_showcase.cpp
)
target_compile_features(SparkleCharacterMovementShowcase PRIVATE cxx_std_23)
set_target_properties(SparkleCharacterMovementShowcase PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(SparkleCharacterMovementShowcase PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Golden/collision
)
target_link_libraries(SparkleCharacterMovementShowcase PRIVATE sparkle::sparkle)
