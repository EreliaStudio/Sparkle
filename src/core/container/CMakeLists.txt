sparkle_add_static_module(sparkle_core_container core::container
    "${PROJECT_SOURCE_DIR}/src/core/container/json/json_object.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/container/json/json_reader.cpp"
)

sparkle_link_libraries(sparkle_core_container PUBLIC sparkle_core_base)

sparkle_register_module_tests()
