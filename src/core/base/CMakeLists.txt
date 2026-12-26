sparkle_add_static_module(sparkle_core_base core::base
    "${PROJECT_SOURCE_DIR}/src/core/base/exception.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/base/file_utils.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/base/uuid.cpp"
)

sparkle_register_module_tests()
