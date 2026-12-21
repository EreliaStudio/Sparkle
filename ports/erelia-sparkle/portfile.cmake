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

# The package-build script writes this marker to build one configuration per
# job. It is also part of the vcpkg ABI hash, so Debug and Release packages
# keep distinct binary-cache entries while sharing the default triplet cache.
if(EXISTS "${CURRENT_PORT_DIR}/ci-package-configuration.txt")
    file(READ "${CURRENT_PORT_DIR}/ci-package-configuration.txt" SPARKLE_PACKAGE_CONFIGURATION)
    string(STRIP "${SPARKLE_PACKAGE_CONFIGURATION}" SPARKLE_PACKAGE_CONFIGURATION)
    if(NOT SPARKLE_PACKAGE_CONFIGURATION MATCHES "^(debug|release)$")
        message(FATAL_ERROR "Invalid ci-package-configuration.txt: ${SPARKLE_PACKAGE_CONFIGURATION}")
    endif()
    set(VCPKG_BUILD_TYPE "${SPARKLE_PACKAGE_CONFIGURATION}")
endif()

# vcpkg scrubs PATH for port builds, so the CI script resolves clang-cl to an
# absolute path; fall back to a plain lookup for source builds outside vcpkg.
if(DEFINED ENV{SPARKLE_CLANG_CL} AND NOT "$ENV{SPARKLE_CLANG_CL}" STREQUAL "")
    set(SPARKLE_CXX_COMPILER "$ENV{SPARKLE_CLANG_CL}")
else()
    set(SPARKLE_CXX_COMPILER clang-cl)
endif()

set(SPARKLE_CONFIGURE_OPTIONS
    ${SPARKLE_FEATURE_OPTIONS}
    -DSPARKLE_BUILD_TESTS=OFF
    "-DCMAKE_CXX_COMPILER=${SPARKLE_CXX_COMPILER}"
    -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded
)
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

if(VCPKG_BUILD_TYPE STREQUAL "debug")
    file(RENAME "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/include")
    file(MAKE_DIRECTORY "${CURRENT_PACKAGES_DIR}/share/sparkle")
endif()

vcpkg_cmake_config_fixup(
    PACKAGE_NAME sparkle
    CONFIG_PATH lib/cmake/sparkle
)

if(VCPKG_BUILD_TYPE STREQUAL "debug" AND EXISTS "${CURRENT_PACKAGES_DIR}/debug/share/sparkle")
    file(COPY "${CURRENT_PACKAGES_DIR}/debug/share/sparkle/" DESTINATION "${CURRENT_PACKAGES_DIR}/share/sparkle")
endif()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/share")

file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")

vcpkg_install_copyright(
    FILE_LIST
        "${SPARKLE_SOURCE_PATH}/LICENSE"
        "${SPARKLE_SOURCE_PATH}/resources/fonts/LICENSE-Liberation.txt"
)
