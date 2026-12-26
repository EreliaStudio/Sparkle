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

sparkle_register_module_tests()
