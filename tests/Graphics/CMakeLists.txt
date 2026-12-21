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
    # Uses MeshVertexLayout::voxel(), which is provided by the graphical Engine target.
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

# Engine layer tests: every graphics test not owned by a lower layer.
set(SPARKLE_ENGINE_TEST_SOURCES ${SPARKLE_GRAPHICS_TEST_SOURCES})
list(REMOVE_ITEM SPARKLE_ENGINE_TEST_SOURCES
    ${SPARKLE_APPLICATION_TEST_SOURCES}
    ${SPARKLE_GPU_TEST_SOURCES}
    ${SPARKLE_WIDGET_TEST_SOURCES}
    ${SPARKLE_CLIPBOARD_TEST_SOURCE}
    ${SPARKLE_TEST_LIBRARY_TEST_SOURCES}
)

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

set(SPARKLE_GRAPHICS_TEST_TARGETS
    SparkleApplicationTestSuite
    SparkleTestLibraryTestSuite
    SparkleGpuTestSuite
    SparkleWidgetTestSuite
    SparkleEngineTestSuite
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
sparkle_add_graphics_test_suite(SparkleEngineTestSuite
    LINKS sparkle::engine
    SOURCES ${SPARKLE_ENGINE_TEST_SOURCES}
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
