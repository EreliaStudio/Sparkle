sparkle_add_core_test_suite(sparkle_tests_engine_ecs3d
    MODULE_LABEL module-engine-ecs3d
    MODULE_TARGET sparkle_engine_ecs3d
    PREFIX Engine.Ecs3d
    SOURCES
        client_entity_hierarchy_test.cpp
        entity_hierarchy_integration_test.cpp
        publishable_entity_test.cpp
        server_entity_hierarchy_test.cpp
        server_entity_hierarchy_tracking_test.cpp
        entity3d_test.cpp
        entity_life_cycle_test.cpp
        mesh_filter_test.cpp
        transform3d_test.cpp
    LINKS sparkle::engine::ecs3d sparkle::engine::ecs2d sparkle::engine::runtime
)
sparkle_discover_core_suite(sparkle_tests_engine_ecs3d)
