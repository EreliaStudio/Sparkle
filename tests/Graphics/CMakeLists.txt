find_package(GTest REQUIRED)
find_package(Stb REQUIRED)

# One test target per module. Test prefixes and module labels are
# consumed by CTest and by the CI module matrix.

set(SPARKLE_TEST_KERNEL_WINDOW_TEST_SOURCES
    "Native/core/winapi_window_test.cpp"
    "Native/core/window_class_test.cpp"
)

set(SPARKLE_TEST_KERNEL_EVENT_TEST_SOURCES
    "Native/core/message_queue_test.cpp"
    "Native/core/wake_event_test.cpp"
)

set(SPARKLE_TEST_APPLICATION_RUNTIME_TEST_SOURCES
    "Integration/core/application/application_test.cpp"
)

set(SPARKLE_TEST_APPLICATION_WINDOW_TEST_SOURCES
    "Native/core/window_native_test.cpp"
    "Native/core/window_state_test.cpp"
    "Native/core/window_test.cpp"
)

set(SPARKLE_TEST_APPLICATION_EVENT_TEST_SOURCES
    "Unit/core/event/event_dispatcher_test.cpp"
    "Unit/core/event/event_test.cpp"
    "Unit/core/event/mouse_moved_event_test.cpp"
)

set(SPARKLE_TEST_APPLICATION_INPUT_TEST_SOURCES
    "Unit/design_pattern/trait/updatable_by_device_trait_test.cpp"
    "Unit/input/input_state_test.cpp"
    "Unit/input/keyboard_test.cpp"
    "Unit/input/mouse_test.cpp"
)

set(SPARKLE_TEST_APPLICATION_WIDGET_TEST_SOURCES
    "Unit/ui/widget/widget_life_cycle_test.cpp"
    "Unit/ui/widget/widget_test.cpp"
)

set(SPARKLE_TEST_APPLICATION_CLIPBOARD_TEST_SOURCES
    "Native/core/clipboard_test.cpp"
)

set(SPARKLE_TEST_GPU_OPENGL_TEST_SOURCES
    "Integration/graphics/opengl/buffer_resources_test.cpp"
    "Integration/graphics/opengl/framebuffer_test.cpp"
    "Integration/graphics/opengl/gpu_resource_test.cpp"
    "Integration/graphics/opengl/point_cubemap_test.cpp"
    "Integration/graphics/opengl/program_test.cpp"
    "Integration/graphics/opengl/shared_framebuffer_test.cpp"
    "Integration/graphics/opengl/texture_sampler_vertex_array_test.cpp"
    "Integration/graphics/opengl/uniform_test.cpp"
    "Unit/graphics/opengl/gpu_resource_handle_test.cpp"
    "Unit/geometry/mesh_buffer_binding_test.cpp"
)

set(SPARKLE_TEST_GPU_RESOURCES_TEST_SOURCES
    "Unit/graphics/texture_resolution_test.cpp"
    "Unit/graphics/font_size_test.cpp"
    "Unit/graphics/font_test.cpp"
    "Unit/graphics/image_test.cpp"
    "Unit/graphics/material_test.cpp"
)

set(SPARKLE_TEST_GPU_RENDERING_TEST_SOURCES
    "Native/core/window_surface_test.cpp"
    "Integration/rendering/render_command_integration_test.cpp"
    "Unit/rendering/draw_font_render_command_test.cpp"
    "Unit/rendering/nine_slice_render_command_test.cpp"
    "Unit/rendering/sprite_render_command_test.cpp"
    "Unit/rendering/text_render_command_test.cpp"
    "Integration/rendering/render_to_framebuffer_command_test.cpp"
    "Unit/rendering/clear_render_command_test.cpp"
    "Unit/rendering/draw_color_mesh_render_command_test.cpp"
    "Unit/rendering/draw_texture_mesh_render_command_test.cpp"
    "Unit/rendering/image_render_command_test.cpp"
    "Unit/rendering/render_command_test.cpp"
    "Unit/rendering/render_pass_test.cpp"
    "Unit/rendering/render_snapshot_contributor_trait_test.cpp"
    "Unit/rendering/render_snapshot_test.cpp"
    "Unit/rendering/scissor_render_command_test.cpp"
    "Unit/rendering/viewport_render_command_test.cpp"
    "Unit/rendering/viewport_uniform_render_command_test.cpp"
)

set(SPARKLE_TEST_UI_LAYOUT_TEST_SOURCES
    "Unit/ui/layout/form_layout_test.cpp"
    "Unit/ui/layout/grid_layout_fixed_columns_test.cpp"
    "Unit/ui/layout/grid_layout_fixed_grid_test.cpp"
    "Unit/ui/layout/grid_layout_fixed_rows_test.cpp"
    "Unit/ui/layout/grid_layout_test.cpp"
    "Unit/ui/layout/layout_test.cpp"
    "Unit/ui/layout/linear_layout_test.cpp"
)

set(SPARKLE_TEST_UI_VIEW_TEST_SOURCES
    "Unit/ui/layout/model_view_test.cpp"
)

set(SPARKLE_TEST_UI_STYLE_TEST_SOURCES
    "Unit/ui/widget/widget_style_test.cpp"
)

set(SPARKLE_TEST_UI_WIDGET_TEST_SOURCES
    "Golden/ui/widget/widget_golden_render_test.cpp"
    "Integration/ui/widget/widget_render_integration_test.cpp"
    "Unit/ui/widget/animation_label_test.cpp"
    "Unit/ui/widget/check_box_test.cpp"
    "Unit/ui/widget/checkable_icon_button_test.cpp"
    "Unit/ui/widget/combo_box_test.cpp"
    "Unit/ui/widget/command_panel_test.cpp"
    "Unit/ui/widget/container_widget_test.cpp"
    "Unit/ui/widget/debug_overlay_test.cpp"
    "Unit/ui/widget/dynamic_text_label_test.cpp"
    "Unit/ui/widget/icon_button_test.cpp"
    "Unit/ui/widget/image_label_test.cpp"
    "Unit/ui/widget/information_message_box_test.cpp"
    "Unit/ui/widget/interface_window_menu_bar_test.cpp"
    "Unit/ui/widget/interface_window_template_test.cpp"
    "Unit/ui/widget/interface_window_test.cpp"
    "Unit/ui/widget/labeled_progress_bar_test.cpp"
    "Unit/ui/widget/menu_bar_menu_break_test.cpp"
    "Unit/ui/widget/menu_bar_menu_item_test.cpp"
    "Unit/ui/widget/menu_bar_menu_test.cpp"
    "Unit/ui/widget/menu_bar_test.cpp"
    "Unit/ui/widget/message_box_test.cpp"
    "Unit/ui/widget/numeric_controls_test.cpp"
    "Unit/ui/widget/panel_test.cpp"
    "Unit/ui/widget/popup_widget_test.cpp"
    "Unit/ui/widget/progress_bar_test.cpp"
    "Unit/ui/widget/prompt_panel_test.cpp"
    "Unit/ui/widget/push_button_test.cpp"
    "Unit/ui/widget/radio_button_group_test.cpp"
    "Unit/ui/widget/radio_button_test.cpp"
    "Unit/ui/widget/request_message_box_test.cpp"
    "Unit/ui/widget/scalable_widget_test.cpp"
    "Unit/ui/widget/screen_test.cpp"
    "Unit/ui/widget/scroll_area_template_test.cpp"
    "Unit/ui/widget/scroll_area_test.cpp"
    "Unit/ui/widget/scroll_bar_test.cpp"
    "Unit/ui/widget/slider_bar_test.cpp"
    "Unit/ui/widget/spacer_widget_test.cpp"
    "Unit/ui/widget/tab_widget_test.cpp"
    "Unit/ui/widget/text_area_test.cpp"
    "Unit/ui/widget/text_edit_test.cpp"
    "Unit/ui/widget/text_label_test.cpp"
    "Unit/ui/widget/toggle_switch_test.cpp"
    "Unit/ui/widget/tooltip_test.cpp"
    "Unit/ui/widget/widget_interaction_test.cpp"
    "Unit/ui/widget/widget_style_reaction_test.cpp"
    "Unit/ui/widget/workspace_test.cpp"
)

set(SPARKLE_TEST_ENGINE_LIGHTING_TEST_SOURCES
    "Integration/rendering/engine/forward_lighting_gpu_test.cpp"
    "Integration/rendering/engine/light_channel_test.cpp"
)

set(SPARKLE_TEST_ENGINE_SHADOW_TEST_SOURCES
    "Unit/shadow_map/result_collection_test.cpp"
    "Performance/shadow_map/projection_test.cpp"
    "Unit/shadow_map/point_budget_test.cpp"
    "Unit/shadow_map/shadow_contributor_test.cpp"
    "Golden/shadow_map/rendering_golden_test.cpp"
)

set(SPARKLE_TEST_ENGINE_BACKEND_TEST_SOURCES
    "Unit/rendering/camera_uniform_render_command_test.cpp"
)

set(SPARKLE_TEST_ENGINE_RENDERING_TEST_SOURCES
    "Integration/rendering/engine/engine_view_contributor_test.cpp"
    "Integration/rendering/engine/engine_view_layers_test.cpp"
    "Integration/rendering/engine/engine_view_lifecycle_test.cpp"
    "Integration/rendering/engine/engine_view_order_test.cpp"
    "Integration/rendering/engine/engine_view_pass_validation_test.cpp"
    "Integration/rendering/engine/engine_view_snapshot_test.cpp"
    "Unit/rendering/engine/camera_component3d_cache_test.cpp"
    "Unit/rendering/engine/camera_component3d_contract_test.cpp"
    "Unit/rendering/engine/camera_component3d_test.cpp"
    "Golden/model3d/object_preview_test.cpp"
    "Integration/model3d/object_test.cpp"
    "Golden/voxel/biome_world_validation_test.cpp"
    "Golden/voxel/chunk_rendering_golden_test.cpp"
    "Golden/voxel/perlin_noise_golden_test.cpp"
    "Golden/voxel/voxel_forward_lighting_golden_test.cpp"
    "Golden/voxel/voxel_renderer_test.cpp"
    "Golden/voxel/voxel_scenes_golden_test.cpp"
    "Golden/voxel/voxel_transparency_golden_test.cpp"
    "Golden/voxel/voxel_view_material_test.cpp"
    "Golden/voxel/voxel_window_transparency_golden_test.cpp"
    "Unit/rendering/engine/skybox_test.cpp"
    "Unit/voxel/voxel_palette_test.cpp"
)

set(SPARKLE_TEST_ENGINE_ENGINE_RUNTIME_TEST_SOURCES
    "Golden/collision/collider_golden_test.cpp"
    "Golden/collision/physics_motion_golden_test.cpp"
    "Golden/collision/raycast_golden_test.cpp"
    "Golden/collision/shape_cast_golden_test.cpp"
    "Integration/rendering/engine/engine_test.cpp"
    "Unit/rendering/engine/engine_inheritance_contract_test.cpp"
)

set(SPARKLE_TEST_ENGINE_ENGINE_WIDGET_TEST_SOURCES
    "Golden/rendering/engine/engine_view_first_image_test.cpp"
    "Integration/rendering/engine/raycast_graphics_integration_test.cpp"
    "Integration/ui/widget/engine_widget_binding_test.cpp"
    "Integration/ui/widget/engine_widget_integration_test.cpp"
    "Integration/ui/widget/engine_widget_test.cpp"
    "Unit/ui/widget/engine_widget_type_test.cpp"
)

set(SPARKLE_TEST_TEST_LIBRARY_TEST_SOURCES
    "../SparkleTestLibrary/tests/gif_comparison_test.cpp"
    "../SparkleTestLibrary/tests/image_comparison_test.cpp"
    "../SparkleTestLibrary/tests/paths_test.cpp"
    "../SparkleTestLibrary/tests/test_file_utils_test.cpp"
    "Integration/graphics/opengl/open_gl_test_context_test.cpp"
)

set(SPARKLE_TEST_PUBLIC_TYPES_TEST_SOURCES
    "Unit/type/public_types_test.cpp"
)

function(sparkle_add_graphics_test_suite target)
    cmake_parse_arguments(ARG "NO_TEST_LIBRARY" "MAIN;MODULE_LABEL;PREFIX" "LINKS;SOURCES;INCLUDES" ${ARGN})
    if(NOT ARG_MAIN)
        set(ARG_MAIN "helpers/main.cpp")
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
        SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../Core/resources/voxel/shapes"
        SPARKLE_TEST_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources"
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
    else()
        target_link_libraries(${target}
            PRIVATE
                ${ARG_LINKS}
                Sparkle::TestLibrary
                GTest::gtest
        )
    endif()
    target_include_directories(${target} PRIVATE
        ${Stb_INCLUDE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/rendering
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/rendering/engine
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/shadow_map
        ${CMAKE_CURRENT_SOURCE_DIR}/helpers/voxel
        ${ARG_INCLUDES}
    )
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    sparkle_add_test_metadata(${target} "${ARG_MODULE_LABEL}" "${ARG_PREFIX}")
endfunction()

sparkle_add_graphics_test_suite(sparkle_tests_kernel_window
    MODULE_LABEL module-kernel-window
    PREFIX Kernel.Window
    MAIN helpers/basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::core::base sparkle::kernel::window
    SOURCES ${SPARKLE_TEST_KERNEL_WINDOW_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_kernel_event
    MODULE_LABEL module-kernel-event
    PREFIX Kernel.Event
    MAIN helpers/basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::core::base sparkle::kernel::event
    SOURCES ${SPARKLE_TEST_KERNEL_EVENT_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_application_runtime
    MODULE_LABEL module-application-runtime
    PREFIX Application.Runtime
    LINKS sparkle::application
    SOURCES ${SPARKLE_TEST_APPLICATION_RUNTIME_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_application_window
    MODULE_LABEL module-application-window
    PREFIX Application.Window
    LINKS sparkle::application
    SOURCES ${SPARKLE_TEST_APPLICATION_WINDOW_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_application_event
    MODULE_LABEL module-application-event
    PREFIX Application.Event
    MAIN helpers/basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::application
    SOURCES ${SPARKLE_TEST_APPLICATION_EVENT_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_application_input
    MODULE_LABEL module-application-input
    PREFIX Application.Input
    MAIN helpers/basic_main.cpp
    NO_TEST_LIBRARY
    LINKS sparkle::application
    SOURCES ${SPARKLE_TEST_APPLICATION_INPUT_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_application_widget
    MODULE_LABEL module-application-widget
    PREFIX Application.Widget
    LINKS sparkle::application
    SOURCES ${SPARKLE_TEST_APPLICATION_WIDGET_TEST_SOURCES}
)

if(WIN32)
    sparkle_add_graphics_test_suite(sparkle_tests_application_clipboard
        MODULE_LABEL module-application-clipboard
        PREFIX Application.Clipboard
        MAIN helpers/clipboard_test_main.cpp
        NO_TEST_LIBRARY
        INCLUDES ${PROJECT_SOURCE_DIR}/src
        LINKS sparkle::application user32
        SOURCES ${SPARKLE_TEST_APPLICATION_CLIPBOARD_TEST_SOURCES}
    )
endif()

sparkle_add_graphics_test_suite(sparkle_tests_gpu_opengl
    MODULE_LABEL module-gpu-opengl
    PREFIX Gpu.Opengl
    LINKS sparkle::gpu sparkle::application
    SOURCES ${SPARKLE_TEST_GPU_OPENGL_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_gpu_resources
    MODULE_LABEL module-gpu-resources
    PREFIX Gpu.Resources
    LINKS sparkle::gpu sparkle::ui::style
    SOURCES ${SPARKLE_TEST_GPU_RESOURCES_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_gpu_rendering
    MODULE_LABEL module-gpu-rendering
    PREFIX Gpu.Rendering
    LINKS sparkle::gpu sparkle::ui::style sparkle::application
    SOURCES ${SPARKLE_TEST_GPU_RENDERING_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_ui_layout
    MODULE_LABEL module-ui-layout
    PREFIX Ui.Layout
    LINKS sparkle::ui::widget
    SOURCES ${SPARKLE_TEST_UI_LAYOUT_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_ui_view
    MODULE_LABEL module-ui-view
    PREFIX Ui.View
    LINKS sparkle::ui::widget
    SOURCES ${SPARKLE_TEST_UI_VIEW_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_ui_style
    MODULE_LABEL module-ui-style
    PREFIX Ui.Style
    LINKS sparkle::ui::widget
    SOURCES ${SPARKLE_TEST_UI_STYLE_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_ui_widget
    MODULE_LABEL module-ui-widget
    PREFIX Ui.Widget
    LINKS sparkle::ui::widget
    SOURCES ${SPARKLE_TEST_UI_WIDGET_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_engine_lighting
    MODULE_LABEL module-engine-lighting
    PREFIX Engine.Lighting
    LINKS sparkle::engine::lighting sparkle::engine::engine_runtime sparkle::engine::rendering
    SOURCES ${SPARKLE_TEST_ENGINE_LIGHTING_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_engine_shadow
    MODULE_LABEL module-engine-shadow
    PREFIX Engine.Shadow
    LINKS sparkle::engine::shadow sparkle::engine::rendering sparkle::engine::engine_runtime sparkle::engine::runtime sparkle::ui::style
    SOURCES ${SPARKLE_TEST_ENGINE_SHADOW_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_engine_backend
    MODULE_LABEL module-engine-backend
    PREFIX Engine.Backend
    LINKS sparkle::engine::backend sparkle::engine::engine_runtime
    SOURCES ${SPARKLE_TEST_ENGINE_BACKEND_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_engine_rendering
    MODULE_LABEL module-engine-rendering
    PREFIX Engine.Rendering
    LINKS sparkle::engine::rendering sparkle::engine::engine_runtime sparkle::engine::engine_widget sparkle::ui::style
    SOURCES ${SPARKLE_TEST_ENGINE_RENDERING_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_engine_engine_runtime
    MODULE_LABEL module-engine-engine-runtime
    PREFIX Engine.EngineRuntime
    LINKS sparkle::engine::engine_runtime sparkle::engine::rendering sparkle::ui::widget sparkle::engine::physics sparkle::engine::world sparkle::core::geometry
    SOURCES ${SPARKLE_TEST_ENGINE_ENGINE_RUNTIME_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_engine_engine_widget
    MODULE_LABEL module-engine-engine-widget
    PREFIX Engine.EngineWidget
    LINKS sparkle::engine::engine_widget sparkle::engine::rendering sparkle::ui::widget sparkle::engine::engine_runtime sparkle::core::geometry
    SOURCES ${SPARKLE_TEST_ENGINE_ENGINE_WIDGET_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_test_library
    MODULE_LABEL module-test-library
    PREFIX TestLibrary
    SOURCES ${SPARKLE_TEST_TEST_LIBRARY_TEST_SOURCES}
)

sparkle_add_graphics_test_suite(sparkle_tests_public_types
    MODULE_LABEL module-public-types
    PREFIX Public.Types
    LINKS sparkle::sparkle
    SOURCES ${SPARKLE_TEST_PUBLIC_TYPES_TEST_SOURCES}
)

set(SPARKLE_GRAPHICS_GENERIC_TEST_TARGETS

    sparkle_tests_kernel_window

    sparkle_tests_kernel_event

    sparkle_tests_application_runtime

    sparkle_tests_application_window

    sparkle_tests_application_event

    sparkle_tests_application_input

    sparkle_tests_application_widget

    sparkle_tests_gpu_opengl

    sparkle_tests_gpu_resources

    sparkle_tests_gpu_rendering

    sparkle_tests_ui_layout

    sparkle_tests_ui_view

    sparkle_tests_ui_style

    sparkle_tests_ui_widget

    sparkle_tests_engine_lighting

    sparkle_tests_engine_shadow

    sparkle_tests_engine_backend

    sparkle_tests_engine_rendering

    sparkle_tests_engine_engine_runtime

    sparkle_tests_engine_engine_widget

    sparkle_tests_test_library

    sparkle_tests_public_types

)

set(SPARKLE_GRAPHICS_TEST_TARGETS ${SPARKLE_GRAPHICS_GENERIC_TEST_TARGETS})
if(WIN32)
    list(APPEND SPARKLE_GRAPHICS_TEST_TARGETS sparkle_tests_application_clipboard)
endif()

add_custom_target(SparkleGraphicsTestSuites DEPENDS ${SPARKLE_GRAPHICS_TEST_TARGETS})

add_custom_target(SparkleKernelTests
    DEPENDS
        sparkle_tests_kernel_window
        sparkle_tests_kernel_event
)
add_custom_target(SparkleGpuTests
    DEPENDS
        sparkle_tests_gpu_opengl
        sparkle_tests_gpu_resources
        sparkle_tests_gpu_rendering
)
set(SPARKLE_APPLICATION_LAYER_TEST_TARGETS
    sparkle_tests_application_runtime
    sparkle_tests_application_window
    sparkle_tests_application_event
    sparkle_tests_application_input
    sparkle_tests_application_widget
)
if(TARGET sparkle_tests_application_clipboard)
    list(APPEND SPARKLE_APPLICATION_LAYER_TEST_TARGETS sparkle_tests_application_clipboard)
endif()
add_custom_target(SparkleApplicationTests DEPENDS ${SPARKLE_APPLICATION_LAYER_TEST_TARGETS})

add_custom_target(SparkleUiTests
    DEPENDS
        sparkle_tests_ui_layout
        sparkle_tests_ui_view
        sparkle_tests_ui_style
        sparkle_tests_ui_widget
)
add_custom_target(SparkleSupportTests
    DEPENDS
        sparkle_tests_test_library
        sparkle_tests_public_types
)
add_dependencies(SparkleEngineTests
    sparkle_tests_engine_lighting
    sparkle_tests_engine_shadow
    sparkle_tests_engine_backend
    sparkle_tests_engine_rendering
    sparkle_tests_engine_engine_runtime
    sparkle_tests_engine_engine_widget
)

if(WIN32)
    sparkle_discover_category(sparkle_tests_application_clipboard Application.Clipboard
        "*" "Graphics;Native" RUN_SERIAL TRUE)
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

foreach(SPARKLE_GRAPHICS_TEST_TARGET IN LISTS SPARKLE_GRAPHICS_GENERIC_TEST_TARGETS)
    get_target_property(SPARKLE_TEST_PREFIX ${SPARKLE_GRAPHICS_TEST_TARGET} SPARKLE_TEST_PREFIX)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
        "${cpuSuites}" "Graphics;CPU;Fast")
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
        "${cpuGolden}" "Graphics;CPU;Golden" RESOURCE_LOCK SparkleGraphics)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
        "${goldenSuites}" "Graphics;Golden" RESOURCE_LOCK SparkleGraphics)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
        "${cpuPerformance}" "Graphics;CPU;Performance;Randomized" RUN_SERIAL TRUE)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
        "${graphicsPerformance}" "Graphics;Performance" RUN_SERIAL TRUE)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
        "${benchmarkSuites}-${performanceCases}" "Graphics;Benchmark" RUN_SERIAL TRUE)
    sparkle_discover_category(${SPARKLE_GRAPHICS_TEST_TARGET} ${SPARKLE_TEST_PREFIX}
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
if(WIN32)
    target_compile_definitions(SparkleBiomeShowcase PRIVATE NOMINMAX)
endif()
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
if(WIN32)
    target_compile_definitions(SparkleCharacterMovementShowcase PRIVATE NOMINMAX)
endif()
target_include_directories(SparkleCharacterMovementShowcase PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Golden/collision
)
target_link_libraries(SparkleCharacterMovementShowcase PRIVATE sparkle::sparkle)
