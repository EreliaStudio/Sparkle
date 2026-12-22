vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

get_filename_component(
    SPARKLE_SOURCE_PATH
    "${CURRENT_PORT_DIR}/../.."
    ABSOLUTE
)

vcpkg_check_features(OUT_FEATURE_OPTIONS SPARKLE_FEATURE_OPTIONS
    FEATURES
        graphics SPARKLE_BUILD_GRAPHICS
        test-library SPARKLE_BUILD_TEST_LIBRARY
)

if(NOT VCPKG_TARGET_IS_WINDOWS AND SPARKLE_BUILD_GRAPHICS)
    message(FATAL_ERROR "erelia-sparkle graphics is supported only on Windows x64 static triplets.")
endif()

if(NOT VCPKG_TARGET_IS_WINDOWS AND SPARKLE_BUILD_TEST_LIBRARY)
    message(FATAL_ERROR "erelia-sparkle test-library is supported only on Windows x64 static triplets.")
endif()

set(SPARKLE_CONFIGURE_OPTIONS
    ${SPARKLE_FEATURE_OPTIONS}
    -DBUILD_TESTING=OFF
)

if(VCPKG_TARGET_IS_WINDOWS)
    # vcpkg scrubs PATH for port builds, so the CI script resolves clang-cl to an
    # absolute path; fall back to a plain lookup for source builds outside vcpkg.
    if(DEFINED ENV{SPARKLE_CLANG_CL} AND NOT "$ENV{SPARKLE_CLANG_CL}" STREQUAL "")
        set(SPARKLE_CXX_COMPILER "$ENV{SPARKLE_CLANG_CL}")
    else()
        set(SPARKLE_CXX_COMPILER clang-cl)
    endif()
    list(APPEND SPARKLE_CONFIGURE_OPTIONS
        "-DCMAKE_CXX_COMPILER=${SPARKLE_CXX_COMPILER}"
        -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded
    )
endif()

if(DEFINED ENV{CMAKE_CXX_COMPILER_LAUNCHER} AND NOT "$ENV{CMAKE_CXX_COMPILER_LAUNCHER}" STREQUAL "")
    list(APPEND SPARKLE_CONFIGURE_OPTIONS
        "-DCMAKE_CXX_COMPILER_LAUNCHER=$ENV{CMAKE_CXX_COMPILER_LAUNCHER}"
    )
endif()

vcpkg_cmake_configure(
    SOURCE_PATH "${SPARKLE_SOURCE_PATH}"
    OPTIONS ${SPARKLE_CONFIGURE_OPTIONS}
)

vcpkg_cmake_install()

vcpkg_cmake_config_fixup(
    PACKAGE_NAME sparkle
    CONFIG_PATH lib/cmake/sparkle
)

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/share")

file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")

vcpkg_install_copyright(
    FILE_LIST
        "${SPARKLE_SOURCE_PATH}/LICENSE"
        "${SPARKLE_SOURCE_PATH}/resources/fonts/LICENSE-Liberation.txt"
)
