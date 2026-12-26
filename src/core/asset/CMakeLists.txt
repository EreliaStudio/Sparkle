sparkle_add_static_module(sparkle_core_asset core::asset
    "${PROJECT_SOURCE_DIR}/src/core/asset/asset_manager.cpp"
)

sparkle_link_libraries(sparkle_core_asset PUBLIC sparkle_core_base sparkle_core_container)

sparkle_add_module_headers(sparkle_core_asset
    "include/core/asset/factory.hpp"
    "include/core/asset/manager.hpp"
    "include/core/asset/resources.hpp"
)

sparkle_register_module_tests(sparkle_core_asset)
