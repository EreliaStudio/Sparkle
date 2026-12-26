sparkle_add_core_test_suite(sparkle_tests_engine_ecs
    MODULE_LABEL module-engine-ecs
    MODULE_TARGET sparkle_engine_ecs
    PREFIX Engine.Ecs
    SOURCES
        contextualizable_trait_test.cpp
        entity_attachment_collection_test.cpp
        entity_attachment_test.cpp
        entity_category_test.cpp
        query_test.cpp
        registry_query_test.cpp
        registry_test.cpp
        system_uniqueness_test.cpp
        void_task_test.cpp
    LINKS sparkle::engine::ecs sparkle::engine::runtime
)
sparkle_discover_core_suite(sparkle_tests_engine_ecs)
