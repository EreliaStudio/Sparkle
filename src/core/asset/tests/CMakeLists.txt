sparkle_add_core_test_suite(sparkle_tests_core_asset
    MODULE_LABEL module-core-asset
    MODULE_TARGET sparkle_core_asset
    PREFIX Core.Asset
    SOURCES
        asset_manager_test.cpp
    LINKS sparkle::core::asset
)
sparkle_discover_core_suite(sparkle_tests_core_asset)
