sparkle_add_core_test_suite(sparkle_tests_engine_voxel
    MODULE_LABEL module-engine-voxel
    MODULE_TARGET sparkle_engine_voxel
    PREFIX Engine.Voxel
    SOURCES
        voxel_json_fixtures_test.cpp
        voxel_packed_file_test.cpp
        voxel_registry_json_test.cpp
        voxel_volume_stream_test.cpp
        mesher_test.cpp
        occlusion.cpp
        prefab_test.cpp
        voxel_foundations_test.cpp
        voxel_occlusion_fixtures_test.cpp
        voxel_volume_test.cpp
    LINKS sparkle::engine::voxel
)
sparkle_discover_core_suite(sparkle_tests_engine_voxel)
