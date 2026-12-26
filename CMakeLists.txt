cmake_minimum_required(VERSION 3.25)

file(READ "${CMAKE_CURRENT_LIST_DIR}/vcpkg.json" SPARKLE_VCPKG_MANIFEST)
string(JSON SPARKLE_VERSION GET "${SPARKLE_VCPKG_MANIFEST}" version)

project(
    sparkle
    VERSION ${SPARKLE_VERSION}
    DESCRIPTION "C++23 engine core with optional UI, OpenGL rendering, and application runtime"
    LANGUAGES CXX
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(BUILD_TESTING "Build the Sparkle unit-test suites" OFF)
include(CTest)

option(SPARKLE_BUILD_GRAPHICS "Build Sparkle graphical application, input, UI and OpenGL support" ON)
option(SPARKLE_BUILD_TEST_LIBRARY "Build and install reusable graphical test utilities" OFF)

set(SPARKLE_PREBUILT_DIR "" CACHE PATH "Directory containing prebuilt Sparkle module library archives")
set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)

set(SPARKLE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(SPARKLE_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(SPARKLE_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")

include(cmake/SparkleModule.cmake)
include(cmake/EmbedResources.cmake)

if(SPARKLE_BUILD_GRAPHICS)
    find_package(GLEW REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Stb REQUIRED)
    if(UNIX AND NOT APPLE)
        find_package(X11 REQUIRED)
    endif()
    add_subdirectory(tools/resource_builder)
endif()

add_subdirectory(src)

sparkle_add_interface_module(sparkle_no_gpu no-gpu)
sparkle_link_libraries(sparkle_no_gpu INTERFACE
    sparkle_core
    sparkle_kernel_network
    sparkle_engine_headless
)

sparkle_add_interface_module(sparkle_all all)
sparkle_link_libraries(sparkle_all INTERFACE sparkle_no_gpu)

if(SPARKLE_BUILD_GRAPHICS)
    set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)
    sparkle_add_interface_module(sparkle_graphics graphics)
    sparkle_link_libraries(sparkle_graphics INTERFACE
        sparkle_application
        sparkle_engine
        sparkle_gpu
        sparkle_ui
    )
    sparkle_link_libraries(sparkle_all INTERFACE sparkle_graphics)
endif()
set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)

sparkle_finalize_resources()

if(SPARKLE_BUILD_TEST_LIBRARY AND NOT SPARKLE_BUILD_GRAPHICS)
    message(FATAL_ERROR "SPARKLE_BUILD_TEST_LIBRARY requires SPARKLE_BUILD_GRAPHICS=ON")
endif()

if(BUILD_TESTING)
    include(cmake/SparkleTests.cmake)
endif()

if(SPARKLE_BUILD_GRAPHICS AND (SPARKLE_BUILD_TEST_LIBRARY OR BUILD_TESTING))
    add_subdirectory(tests/SparkleTestLibrary)
endif()

if(BUILD_TESTING)
    get_property(SPARKLE_MODULE_TEST_DIRS GLOBAL PROPERTY SPARKLE_MODULE_TEST_DIRS)
    foreach(test_directory IN LISTS SPARKLE_MODULE_TEST_DIRS)
        add_subdirectory("${test_directory}")
    endforeach()
    add_subdirectory(tests)

    get_property(SPARKLE_CORE_TEST_TARGETS GLOBAL PROPERTY SPARKLE_CORE_TEST_TARGETS)
    get_property(SPARKLE_GRAPHICS_TEST_TARGETS GLOBAL PROPERTY SPARKLE_GRAPHICS_TEST_TARGETS)
    set(SPARKLE_ALL_TEST_TARGETS ${SPARKLE_CORE_TEST_TARGETS} ${SPARKLE_GRAPHICS_TEST_TARGETS})
    set(SPARKLE_LAYER_TEST_TARGETS)
    foreach(_layer_entry IN ITEMS "core;Core" "engine;Engine" "kernel;Kernel" "gpu;Gpu" "application;Application" "ui;Ui")
        list(GET _layer_entry 0 _layer)
        list(GET _layer_entry 1 _layer_title)
        set(_layer_targets)
        foreach(_test_target IN LISTS SPARKLE_ALL_TEST_TARGETS)
            if(_test_target MATCHES "^sparkle_tests_${_layer}_")
                list(APPEND _layer_targets "${_test_target}")
            endif()
        endforeach()
        if(_layer_targets OR _layer STREQUAL "core" OR _layer STREQUAL "engine")
            add_custom_target(Sparkle${_layer_title}Tests DEPENDS ${_layer_targets})
            list(APPEND SPARKLE_LAYER_TEST_TARGETS Sparkle${_layer_title}Tests)
        endif()
    endforeach()

    if(SPARKLE_BUILD_GRAPHICS)
        list(APPEND SPARKLE_LAYER_TEST_TARGETS SparkleSupportTests)
    endif()

    add_custom_target(SparkleAllTests)
    add_dependencies(SparkleAllTests ${SPARKLE_LAYER_TEST_TARGETS} SparklePublicHeaderChecks)
endif()

sparkle_write_module_graph("${CMAKE_CURRENT_BINARY_DIR}/sparkle-module-graph.tsv")

if(NOT SPARKLE_PREBUILT_DIR)
# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------

get_property(SPARKLE_INSTALL_MODULES GLOBAL PROPERTY SPARKLE_MODULE_TARGETS)
set(SPARKLE_COMPILED_TARGETS)
set(SPARKLE_INTERFACE_TARGETS)
foreach(_module IN LISTS SPARKLE_INSTALL_MODULES)
    get_target_property(_kind "${_module}" SPARKLE_MODULE_KIND)
    if(_kind STREQUAL "interface")
        list(APPEND SPARKLE_INTERFACE_TARGETS "${_module}")
    else()
        list(APPEND SPARKLE_COMPILED_TARGETS "${_module}")
    endif()
endforeach()

install(
    TARGETS ${SPARKLE_COMPILED_TARGETS}
    EXPORT sparkleTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(
    TARGETS ${SPARKLE_INTERFACE_TARGETS}
    EXPORT sparkleTargets
)

if(SPARKLE_BUILD_GRAPHICS)
    install(
        DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
else()
    install(
        DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        PATTERN "application" EXCLUDE
        PATTERN "gpu" EXCLUDE
        PATTERN "kernel" EXCLUDE
        PATTERN "ui" EXCLUDE
        PATTERN "backend" EXCLUDE
        PATTERN "lighting" EXCLUDE
        PATTERN "rendering" EXCLUDE
        PATTERN "shadow" EXCLUDE
        PATTERN "shadow_data" EXCLUDE
        PATTERN "engine.hpp" EXCLUDE
        PATTERN "engine_widget.hpp" EXCLUDE
        PATTERN "sparkle.hpp" EXCLUDE
        PATTERN "sparkle_graphics.hpp" EXCLUDE
    )
endif()
install(
    FILES
        LICENSE
        THIRD_PARTY_NOTICES.md
        resources/fonts/LICENSE-Liberation.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/sparkle
)

configure_package_config_file(
    cmake/sparkleConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/sparkleConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sparkle
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/sparkleConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(
    EXPORT sparkleTargets
    FILE sparkleTargets.cmake
    NAMESPACE sparkle::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sparkle
)
install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/sparkleConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/sparkleConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sparkle
)
endif()
