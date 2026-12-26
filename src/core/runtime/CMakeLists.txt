sparkle_add_static_module(sparkle_core_runtime core::runtime
    "${PROJECT_SOURCE_DIR}/src/core/runtime/exception_logging.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/runtime/logger.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/runtime/profiler.cpp"
)

sparkle_link_libraries(sparkle_core_runtime PUBLIC sparkle_core_base sparkle_core_container)

sparkle_register_module_tests()
