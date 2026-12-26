sparkle_add_graphics_test_suite(sparkle_tests_engine_engine_runtime
    MODULE_LABEL module-engine-engine-runtime
    MODULE_TARGET sparkle_engine_engine_runtime
    PREFIX Engine.EngineRuntime
    LINKS sparkle::engine::engine_runtime sparkle::engine::rendering sparkle::ui::widget sparkle::engine::physics sparkle::engine::world sparkle::core::geometry
    SOURCES
        collider_golden_test.cpp
        physics_motion_golden_test.cpp
        raycast_golden_test.cpp
        shape_cast_golden_test.cpp
        engine_test.cpp
        engine_inheritance_contract_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_engine_engine_runtime)
