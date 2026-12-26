sparkle_add_graphics_test_suite(sparkle_tests_engine_rendering
    MODULE_LABEL module-engine-rendering
    MODULE_TARGET sparkle_engine_rendering
    PREFIX Engine.Rendering
    LINKS sparkle::engine::rendering sparkle::engine::engine_runtime sparkle::engine::engine_widget sparkle::ui::style
    SOURCES
        engine_view_contributor_test.cpp
        engine_view_layers_test.cpp
        engine_view_lifecycle_test.cpp
        engine_view_order_test.cpp
        engine_view_pass_validation_test.cpp
        engine_view_snapshot_test.cpp
        camera_component3d_cache_test.cpp
        camera_component3d_contract_test.cpp
        camera_component3d_test.cpp
        object_preview_test.cpp
        object_test.cpp
        biome_world_validation_test.cpp
        chunk_rendering_golden_test.cpp
        perlin_noise_golden_test.cpp
        voxel_forward_lighting_golden_test.cpp
        voxel_renderer_test.cpp
        voxel_scenes_golden_test.cpp
        voxel_transparency_golden_test.cpp
        voxel_view_material_test.cpp
        voxel_window_transparency_golden_test.cpp
        skybox_test.cpp
        voxel_palette_test.cpp
)

# Presentation-only executable: never discovered by CTest or included in coverage.
add_executable(SparkleBiomeShowcase EXCLUDE_FROM_ALL
    biome_showcase.cpp
)
target_compile_features(SparkleBiomeShowcase PRIVATE cxx_std_23)
set_target_properties(SparkleBiomeShowcase PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(SparkleBiomeShowcase PRIVATE /bigobj)
endif()
target_compile_definitions(SparkleBiomeShowcase PRIVATE
    SPARKLE_VOXEL_SHAPES_DIR="${SPARKLE_TESTS_RESOURCES_DIR}/voxel/shapes"
)
if(WIN32)
    target_compile_definitions(SparkleBiomeShowcase PRIVATE NOMINMAX)
endif()
target_include_directories(SparkleBiomeShowcase PRIVATE
    ${SPARKLE_TESTS_HELPERS_DIR}/voxel
)
target_link_libraries(SparkleBiomeShowcase PRIVATE sparkle::engine::backend sparkle::engine::ecs3d sparkle::engine::engine_runtime sparkle::engine::light sparkle::engine::rendering sparkle::engine::shadow sparkle::engine::world sparkle::gpu::rendering sparkle::ui::widget Sparkle::TestLibrary)
sparkle_discover_graphics_suite(sparkle_tests_engine_rendering)
