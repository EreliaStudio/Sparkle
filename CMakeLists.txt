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
sparkle_add_module_owned_files(sparkle_no_gpu header
    "include/sparkle_no_gpu.hpp"
    "include/sparkle_simulation.hpp"
)

sparkle_add_interface_module(sparkle_all all)
sparkle_link_libraries(sparkle_all INTERFACE sparkle_no_gpu)
sparkle_add_module_owned_files(sparkle_all header
    "include/sparkle.hpp"
)

sparkle_add_module_owned_files(sparkle_core header
    "include/sparkle_core.hpp"
)

if(SPARKLE_BUILD_GRAPHICS)
    set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)
    sparkle_add_interface_module(sparkle_graphics graphics)
    sparkle_link_libraries(sparkle_graphics INTERFACE
        sparkle_application
        sparkle_engine
        sparkle_gpu
        sparkle_ui
    )
    sparkle_add_module_owned_files(sparkle_graphics header
        "include/sparkle_graphics.hpp"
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
    foreach(test_entry IN LISTS SPARKLE_MODULE_TEST_DIRS)
        string(REPLACE "|" ";" test_fields "${test_entry}")
        list(GET test_fields 0 test_directory)
        list(GET test_fields 1 test_owner)
        set(SPARKLE_ACTIVE_MODULE_TARGET "${test_owner}")
        add_subdirectory("${test_directory}")
    endforeach()
    unset(SPARKLE_ACTIVE_MODULE_TARGET)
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

sparkle_collect_install_targets(SPARKLE_COMPILED_TARGETS SPARKLE_INTERFACE_TARGETS)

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

set(SPARKLE_CONFIG_COMPONENT_TARGETS "")
set(SPARKLE_COMPONENT_KEYS "")
set(SPARKLE_SHORT_COMPONENT_ALIASES "")
foreach(_component_target IN LISTS SPARKLE_COMPILED_TARGETS SPARKLE_INTERFACE_TARGETS)
    get_target_property(_export_name "${_component_target}" EXPORT_NAME)
    string(TOLOWER "${_export_name}" _component_key)
    string(REPLACE "::" "_" _component_key "${_component_key}")
    string(REPLACE "-" "_" _component_key "${_component_key}")
    if(NOT _component_key IN_LIST SPARKLE_COMPONENT_KEYS)
        list(APPEND SPARKLE_COMPONENT_KEYS "${_component_key}")
        string(APPEND SPARKLE_CONFIG_COMPONENT_TARGETS
            "    \"${_component_key}=sparkle::${_export_name}\"\n"
        )
    endif()
    if(_export_name MATCHES "^[^:]+::(.+)$")
        set(_module_suffix "${CMAKE_MATCH_1}")
        if(NOT _export_name MATCHES "^resources::")
            string(TOLOWER "${_module_suffix}" _short_key)
            string(REPLACE "-" "_" _short_key "${_short_key}")
            if(NOT DEFINED SPARKLE_SHORT_TARGET_${_short_key})
                set(SPARKLE_SHORT_TARGET_${_short_key} "${_component_target}")
                list(APPEND SPARKLE_SHORT_COMPONENT_ALIASES "${_short_key}")
            elseif(NOT "${SPARKLE_SHORT_TARGET_${_short_key}}" STREQUAL "${_component_target}")
                set(SPARKLE_SHORT_TARGET_${_short_key} "AMBIGUOUS")
            endif()
        endif()
    endif()
endforeach()
foreach(_short_key IN LISTS SPARKLE_SHORT_COMPONENT_ALIASES)
    if(_short_key IN_LIST SPARKLE_COMPONENT_KEYS)
        continue()
    endif()
    set(_short_target "${SPARKLE_SHORT_TARGET_${_short_key}}")
    if(_short_target STREQUAL "AMBIGUOUS")
        continue()
    endif()
    get_target_property(_short_export_name "${_short_target}" EXPORT_NAME)
    list(APPEND SPARKLE_COMPONENT_KEYS "${_short_key}")
    string(APPEND SPARKLE_CONFIG_COMPONENT_TARGETS
        "    \"${_short_key}=sparkle::${_short_export_name}\"\n"
    )
endforeach()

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
