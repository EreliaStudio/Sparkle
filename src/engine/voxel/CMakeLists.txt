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

sparkle_add_module_headers(sparkle_engine_voxel
    "include/engine/voxel/cell.hpp"
    "include/engine/voxel/chunk_coordinate.hpp"
    "include/engine/voxel/constants.hpp"
    "include/engine/voxel/definition.hpp"
    "include/engine/voxel/geometry.hpp"
    "include/engine/voxel/mesher.hpp"
    "include/engine/voxel/occlusion/algorithm.hpp"
    "include/engine/voxel/occlusion/cache.hpp"
    "include/engine/voxel/occlusion/result.hpp"
    "include/engine/voxel/packed_cell.hpp"
    "include/engine/voxel/prefab.hpp"
    "include/engine/voxel/shape.hpp"
    "include/engine/voxel/volume.hpp"
)

sparkle_register_module_tests(sparkle_engine_voxel)
