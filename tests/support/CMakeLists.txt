add_subdirectory(public-headers)

if(SPARKLE_BUILD_GRAPHICS)
    add_subdirectory(test-library)
    add_subdirectory(public-types)

    add_custom_target(SparkleSupportTests
        DEPENDS
            sparkle_tests_test_library
            sparkle_tests_public_types
    )
endif()
