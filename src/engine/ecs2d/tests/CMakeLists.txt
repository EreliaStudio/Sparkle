sparkle_add_core_test_suite(sparkle_tests_engine_ecs2d
    MODULE_LABEL module-engine-ecs2d
    MODULE_TARGET sparkle_engine_ecs2d
    PREFIX Engine.Ecs2d
    SOURCES
        transform2d_test.cpp
    LINKS sparkle::engine::ecs2d
)
sparkle_discover_core_suite(sparkle_tests_engine_ecs2d)
