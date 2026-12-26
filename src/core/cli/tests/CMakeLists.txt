sparkle_add_core_test_suite(sparkle_tests_core_cli
    MODULE_LABEL module-core-cli
    MODULE_TARGET sparkle_core_cli
    PREFIX Core.Cli
    SOURCES
        argument_parser_test.cpp
        command_parser_test.cpp
        translator_test.cpp
    LINKS sparkle::core::cli sparkle::core::base
)
sparkle_discover_core_suite(sparkle_tests_core_cli)
