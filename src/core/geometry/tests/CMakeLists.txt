sparkle_add_core_test_suite(sparkle_tests_core_geometry
    MODULE_LABEL module-core-geometry
    MODULE_TARGET sparkle_core_geometry
    PREFIX Core.Geometry
    SOURCES
        bvh_benchmark.cpp
        mesh_bvh_benchmark.cpp
        axis_aligned_box_test.cpp
        bvh_test.cpp
        camera_3d_test.cpp
        geometric_mesh_test.cpp
        grid_2d_test.cpp
        mesh_optimizer_test.cpp
        mesh_test.cpp
        ray_test.cpp
        primitive3d_mesh_test.cpp
        primitive_geometry_mesh_test.cpp
    LINKS sparkle::core::geometry
)
sparkle_discover_core_suite(sparkle_tests_core_geometry)
