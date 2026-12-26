sparkle_add_static_module(sparkle_core_patterns core::patterns
    "${PROJECT_SOURCE_DIR}/src/core/patterns/publishable.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/activable_trait.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/name_trait.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/resizeable_trait.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/versioned_trait.cpp"
)

sparkle_link_libraries(sparkle_core_patterns
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_math
        sparkle_core_runtime
)

sparkle_register_module_tests()
