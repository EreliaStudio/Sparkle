sparkle_add_static_module(sparkle_core_geometry core::geometry
    "${PROJECT_SOURCE_DIR}/src/core/geometry/bvh.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/geometry/camera_3d.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/geometry/mesh_bvh.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/geometry/mesh_optimizer.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/geometry/primitive3d_mesh.cpp"
)

sparkle_link_libraries(sparkle_core_geometry
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_math
)

sparkle_add_module_headers(sparkle_core_geometry
    "include/core/geometry/axis_aligned_box.hpp"
    "include/core/geometry/bvh.hpp"
    "include/core/geometry/camera_3d.hpp"
    "include/core/geometry/color_mesh_2d.hpp"
    "include/core/geometry/constants.hpp"
    "include/core/geometry/geometric_mesh.hpp"
    "include/core/geometry/grid_2d.hpp"
    "include/core/geometry/mesh.hpp"
    "include/core/geometry/mesh_3d.hpp"
    "include/core/geometry/mesh_bvh.hpp"
    "include/core/geometry/mesh_data.hpp"
    "include/core/geometry/mesh_filter.hpp"
    "include/core/geometry/primitive3d_mesh.hpp"
    "include/core/geometry/primitive_mesh.hpp"
    "include/core/geometry/ray.hpp"
    "include/core/geometry/texture_mesh_2d.hpp"
    "include/core/geometry/texture_mesh_3d.hpp"
)

sparkle_register_module_tests(sparkle_core_geometry)
