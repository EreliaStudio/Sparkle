sparkle_add_graphics_test_suite(sparkle_tests_engine_shadow
    MODULE_LABEL module-engine-shadow
    MODULE_TARGET sparkle_engine_shadow
    PREFIX Engine.Shadow
    LINKS sparkle::engine::shadow sparkle::engine::rendering sparkle::engine::engine_runtime sparkle::engine::runtime sparkle::ui::style
    SOURCES
        result_collection_test.cpp
        projection_test.cpp
        point_budget_test.cpp
        shadow_contributor_test.cpp
        rendering_golden_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_engine_shadow)
