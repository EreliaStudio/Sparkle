sparkle_add_static_module(sparkle_core_cli core::cli
    "${PROJECT_SOURCE_DIR}/src/core/cli/argument_parser.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/cli/command_parser.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/cli/translator.cpp"
)

sparkle_link_libraries(sparkle_core_cli
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_runtime
)

sparkle_register_module_tests()
