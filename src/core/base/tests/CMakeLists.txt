sparkle_add_core_test_suite(sparkle_tests_core_base
    MODULE_LABEL module-core-base
    MODULE_TARGET sparkle_core_base
    PREFIX Core.Base
    SOURCES
        concept_test.cpp
        file_utils_test.cpp
        activation_status_test.cpp
        alignment_test.cpp
        color_test.cpp
        orientation_test.cpp
        uuid_test.cpp
        contract_provider_test.cpp
        life_cycle_test.cpp
        focus_mode_test.cpp
    LINKS sparkle::core::base
)
sparkle_discover_core_suite(sparkle_tests_core_base)
