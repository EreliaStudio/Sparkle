sparkle_add_core_test_suite(sparkle_tests_engine_light
    MODULE_LABEL module-engine-light
    MODULE_TARGET sparkle_engine_light
    PREFIX Engine.Light
    SOURCES
        light_components_test.cpp
        light_prioritizer_test.cpp
        light_scene_test.cpp
    LINKS sparkle::engine::light sparkle::engine::runtime
)
sparkle_discover_core_suite(sparkle_tests_engine_light)
