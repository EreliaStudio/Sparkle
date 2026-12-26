sparkle_add_static_module(sparkle_core_math core::math
    "${PROJECT_SOURCE_DIR}/src/core/math/perlin.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/math/quaternion.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/math/rect2d.cpp"
)

sparkle_link_libraries(sparkle_core_math PUBLIC sparkle_core_base sparkle_core_container)

sparkle_register_module_tests()
