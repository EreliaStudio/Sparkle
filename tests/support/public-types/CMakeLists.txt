sparkle_add_graphics_test_suite(sparkle_tests_public_types
    MODULE_LABEL module-public-types
    PREFIX Public.Types
    LINKS sparkle::all
    SOURCES
        public_types_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_public_types)
