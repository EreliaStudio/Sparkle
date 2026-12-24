sparkle_add_core_test_suite(sparkle_tests_engine_runtime
    MODULE_LABEL module-engine-runtime
    PREFIX Engine.Runtime
    SOURCES
        engine_services_test.cpp
        simulation_test.cpp
    LINKS sparkle::engine::runtime sparkle::core::geometry
)
sparkle_discover_core_suite(sparkle_tests_engine_runtime)
