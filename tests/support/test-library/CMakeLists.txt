sparkle_add_graphics_test_suite(sparkle_tests_test_library
    MODULE_LABEL module-test-library
    PREFIX TestLibrary
    SOURCES
        gif_comparison_test.cpp
        image_comparison_test.cpp
        paths_test.cpp
        test_file_utils_test.cpp
        open_gl_test_context_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_test_library)
