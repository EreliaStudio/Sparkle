sparkle_add_core_test_suite(sparkle_tests_core_math
    MODULE_LABEL module-core-math
    MODULE_TARGET sparkle_core_math
    PREFIX Core.Math
    SOURCES
        matrix_test.cpp
        perlin_test.cpp
        quaternion_test.cpp
        rect2d_test.cpp
        vector2_test.cpp
        vector3_test.cpp
        vector4_test.cpp
    LINKS sparkle::core::math
)
sparkle_discover_core_suite(sparkle_tests_core_math)
