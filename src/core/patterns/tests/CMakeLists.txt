sparkle_add_core_test_suite(sparkle_tests_core_patterns
    MODULE_LABEL module-core-patterns
    MODULE_TARGET sparkle_core_patterns
    PREFIX Core.Patterns
    SOURCES
        publishable_extended_test.cpp
        memento_bytes_test.cpp
        publishable_contract_test.cpp
        publishable_test.cpp
        singleton_test.cpp
        activable_trait_test.cpp
        geometry_state_trait_test.cpp
        inherence_child_edition_test.cpp
        inherence_trait_test.cpp
        name_trait_test.cpp
        query_source_trait_test.cpp
        resizeable_trait_test.cpp
        statefull_trait_test.cpp
        updatable_trait_test.cpp
        versioned_trait_test.cpp
    LINKS sparkle::core::patterns sparkle::core::runtime
)
sparkle_discover_core_suite(sparkle_tests_core_patterns)
