sparkle_add_static_module(sparkle_engine_voxel engine::voxel
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/cell.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/definition.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/definition_builder.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/definition_registry.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/geometry.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/mesher.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/occlusion/algorithm.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/occlusion/cache.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/occlusion/result.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/prefab.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/shape.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/shape_registry.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/volume.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/voxel/volume_packed_cell.cpp"
)

sparkle_link_libraries(sparkle_engine_voxel PUBLIC sparkle_core_base sparkle_core_container sparkle_core_geometry sparkle_core_math sparkle_core_runtime sparkle_engine_network)

sparkle_register_module_tests()
