sparkle_add_static_module(sparkle_core_math core::math
    "${PROJECT_SOURCE_DIR}/src/core/math/perlin.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/math/quaternion.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/math/rect2d.cpp"
)

sparkle_link_libraries(sparkle_core_math PUBLIC sparkle_core_base sparkle_core_container)

sparkle_add_module_headers(sparkle_core_math
    "include/core/math/constants.hpp"
    "include/core/math/domain_warp.hpp"
    "include/core/math/matrix.hpp"
    "include/core/math/perlin.hpp"
    "include/core/math/quaternion.hpp"
    "include/core/math/rect2d.hpp"
    "include/core/math/saturated_arithmetic.hpp"
    "include/core/math/vector2.hpp"
    "include/core/math/vector3.hpp"
    "include/core/math/vector4.hpp"
)

sparkle_register_module_tests(sparkle_core_math)
