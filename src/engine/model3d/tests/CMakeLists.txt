sparkle_add_core_test_suite(sparkle_tests_engine_model3d
    MODULE_LABEL module-engine-model3d
    MODULE_TARGET sparkle_engine_model3d
    PREFIX Engine.Model3d
    SOURCES
        animator_test.cpp
        blueprint_element_test.cpp
        blueprint_test.cpp
        object_base_test.cpp
    LINKS sparkle::engine::model3d
)
sparkle_discover_core_suite(sparkle_tests_engine_model3d)
