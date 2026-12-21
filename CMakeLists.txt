cmake_minimum_required(VERSION 3.25)

project(
    sparkle
    VERSION 0.1.5
    DESCRIPTION "C++23 engine core with optional UI, OpenGL rendering, and application runtime"
    LANGUAGES CXX
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)

option(SPARKLE_BUILD_GRAPHICS "Build Sparkle graphical application, input, UI and OpenGL support" ON)
option(SPARKLE_BUILD_TESTS "Build the Sparkle unit-test suites" OFF)
option(SPARKLE_BUILD_TEST_LIBRARY "Build and install reusable graphical test utilities" OFF)

set(SPARKLE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(SPARKLE_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(SPARKLE_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")

function(sparkle_configure_layer target export_name)
    set_target_properties(${target} PROPERTIES
        EXPORT_NAME ${export_name}
        OUTPUT_NAME ${target}
        CXX_EXTENSIONS OFF
        DEBUG_POSTFIX d
    )
    get_target_property(SPARKLE_TARGET_TYPE ${target} TYPE)
    if(SPARKLE_TARGET_TYPE STREQUAL "INTERFACE_LIBRARY")
        target_compile_features(${target} INTERFACE cxx_std_23)
        target_include_directories(${target}
            INTERFACE
                $<BUILD_INTERFACE:${SPARKLE_INCLUDE_DIR}>
                $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        )
        return()
    endif()

    target_compile_features(${target} PUBLIC cxx_std_23)
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${SPARKLE_INCLUDE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE
            ${SPARKLE_SOURCE_DIR}
    )
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:RelWithDebInfo>:-gcodeview>
            $<$<CONFIG:Release>:-gcodeview>
        )
    elseif(MSVC)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:RelWithDebInfo>:/Z7>
            $<$<CONFIG:Release>:/Z7>
        )
    endif()
endfunction()

function(sparkle_add_static_module target export_name)
    add_library(${target} STATIC ${ARGN})
    add_library(sparkle::${export_name} ALIAS ${target})
    sparkle_configure_layer(${target} ${export_name})
endfunction()

function(sparkle_add_interface_module target export_name)
    add_library(${target} INTERFACE)
    add_library(sparkle::${export_name} ALIAS ${target})
    sparkle_configure_layer(${target} ${export_name})
endfunction()

# Core leaf modules. Dependencies follow the actual public includes rather
# than the historical monolithic sparkle_core target.
sparkle_add_static_module(sparkle_base base
    "${SPARKLE_SOURCE_DIR}/base/exception.cpp"
    "${SPARKLE_SOURCE_DIR}/base/file_utils.cpp"
)

file(GLOB_RECURSE SPARKLE_TYPE_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/type/*.cpp")
sparkle_add_static_module(sparkle_type type ${SPARKLE_TYPE_SOURCES})

sparkle_add_interface_module(sparkle_contract contract)

file(GLOB_RECURSE SPARKLE_CONTAINER_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/container/*.cpp")
sparkle_add_static_module(sparkle_container container ${SPARKLE_CONTAINER_SOURCES})
target_link_libraries(sparkle_container PUBLIC sparkle_contract sparkle_base)

file(GLOB_RECURSE SPARKLE_MATH_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/math/*.cpp")
sparkle_add_static_module(sparkle_math math ${SPARKLE_MATH_SOURCES})
target_link_libraries(sparkle_math PUBLIC sparkle_container sparkle_base)

sparkle_add_interface_module(sparkle_grid grid)
target_link_libraries(sparkle_grid INTERFACE sparkle_container sparkle_math)

file(GLOB_RECURSE SPARKLE_DESIGN_PATTERN_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/design_pattern/*.cpp")
sparkle_add_static_module(sparkle_design_pattern design_pattern ${SPARKLE_DESIGN_PATTERN_SOURCES})
target_link_libraries(sparkle_design_pattern
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
        sparkle_math
        sparkle_type
        sparkle_diagnostics
)

sparkle_add_interface_module(sparkle_timing timing)
target_link_libraries(sparkle_timing INTERFACE sparkle_base)

file(GLOB_RECURSE SPARKLE_DIAGNOSTICS_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/diagnostics/*.cpp")
sparkle_add_static_module(sparkle_diagnostics diagnostics ${SPARKLE_DIAGNOSTICS_SOURCES})
target_link_libraries(sparkle_diagnostics
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
        sparkle_timing
)

file(GLOB_RECURSE SPARKLE_GEOMETRY_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/geometry/*.cpp")
sparkle_add_static_module(sparkle_geometry geometry ${SPARKLE_GEOMETRY_SOURCES})
target_link_libraries(sparkle_geometry
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
        sparkle_math
        sparkle_type
)

file(GLOB_RECURSE SPARKLE_PRIMITIVE3D_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/primitive3d/*.cpp")
sparkle_add_static_module(sparkle_primitive3d primitive3d ${SPARKLE_PRIMITIVE3D_SOURCES})
target_link_libraries(sparkle_primitive3d PUBLIC sparkle_geometry)

file(GLOB_RECURSE SPARKLE_ASSET_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/asset/*.cpp")
sparkle_add_static_module(sparkle_asset asset ${SPARKLE_ASSET_SOURCES})
target_link_libraries(sparkle_asset PUBLIC sparkle_container sparkle_base)

file(GLOB_RECURSE SPARKLE_SYSTEM_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/system/*.cpp")
sparkle_add_static_module(sparkle_system system ${SPARKLE_SYSTEM_SOURCES})
target_link_libraries(sparkle_system PUBLIC sparkle_container sparkle_base sparkle_diagnostics)

sparkle_add_interface_module(sparkle_threading threading)
target_link_libraries(sparkle_threading INTERFACE sparkle_contract sparkle_base)

sparkle_add_interface_module(sparkle_context context)
target_link_libraries(sparkle_context INTERFACE sparkle_diagnostics)

set(SPARKLE_CORE_LEAF_TARGETS
    sparkle_asset
    sparkle_container
    sparkle_context
    sparkle_contract
    sparkle_base
    sparkle_design_pattern
    sparkle_diagnostics
    sparkle_geometry
    sparkle_grid
    sparkle_math
    sparkle_primitive3d
    sparkle_system
    sparkle_threading
    sparkle_timing
    sparkle_type
)
sparkle_add_interface_module(sparkle_core core)
target_link_libraries(sparkle_core INTERFACE ${SPARKLE_CORE_LEAF_TARGETS})

if(SPARKLE_BUILD_TESTS)
    target_compile_definitions(sparkle_core INTERFACE SPARKLE_ENABLE_GENERATION_PROFILING)
endif()

file(GLOB_RECURSE SPARKLE_NETWORK_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/network/*.cpp")
sparkle_add_static_module(sparkle_network network ${SPARKLE_NETWORK_SOURCES})
target_link_libraries(sparkle_network
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_diagnostics
        sparkle_base
)
if(WIN32)
    target_link_libraries(sparkle_network PRIVATE ws2_32)
endif()

file(GLOB_RECURSE SPARKLE_SIMULATION_SOURCES
    CONFIGURE_DEPENDS
    "${SPARKLE_SOURCE_DIR}/simulation/*.cpp"
)
sparkle_add_static_module(sparkle_simulation simulation ${SPARKLE_SIMULATION_SOURCES})
target_link_libraries(sparkle_simulation PUBLIC sparkle_network sparkle_core)

sparkle_add_interface_module(sparkle_all all)
target_link_libraries(sparkle_all INTERFACE sparkle_simulation)

if(SPARKLE_BUILD_GRAPHICS)
    find_package(GLEW REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Stb REQUIRED)

    add_subdirectory(tools/resource_builder)
    include(cmake/EmbedResources.cmake)

    file(GLOB_RECURSE SPARKLE_PLATFORM_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/platform/*.cpp"
    )
    sparkle_add_static_module(sparkle_platform platform ${SPARKLE_PLATFORM_SOURCES})
    target_compile_definitions(sparkle_platform PUBLIC UNICODE _UNICODE NOMINMAX)
    target_link_libraries(sparkle_platform PUBLIC sparkle_math sparkle_base)
    if(WIN32)
        target_link_libraries(sparkle_platform PRIVATE user32)
    endif()

    file(GLOB_RECURSE SPARKLE_GPU_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/gpu/*.cpp"
    )
    sparkle_add_static_module(sparkle_gpu gpu ${SPARKLE_GPU_SOURCES})
    target_compile_definitions(sparkle_gpu PUBLIC UNICODE _UNICODE NOMINMAX)
    target_include_directories(sparkle_gpu PRIVATE ${Stb_INCLUDE_DIR})
    target_link_libraries(sparkle_gpu
        PUBLIC
            sparkle_core
            sparkle_platform
            GLEW::GLEW
            OpenGL::GL
    )
    if(WIN32)
        target_link_libraries(sparkle_gpu PRIVATE user32)
    endif()

    file(GLOB_RECURSE SPARKLE_GPU_RESOURCES
        CONFIGURE_DEPENDS
        RELATIVE "${SPARKLE_RESOURCE_DIR}"
        "${SPARKLE_RESOURCE_DIR}/shaders/*"
    )
    list(FILTER SPARKLE_GPU_RESOURCES EXCLUDE REGEX "(^|/)\.")
    sparkle_embed_resources(
        TARGET sparkle_gpu
        NAME gpu
        ROOT "${SPARKLE_RESOURCE_DIR}"
        FILES ${SPARKLE_GPU_RESOURCES}
    )

    file(GLOB_RECURSE SPARKLE_APPLICATION_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/application/*.cpp"
    )
    sparkle_add_static_module(sparkle_application application ${SPARKLE_APPLICATION_SOURCES})
    target_link_libraries(sparkle_application PUBLIC sparkle_gpu sparkle_platform)
    if(WIN32)
        target_link_libraries(sparkle_application PRIVATE user32)
    endif()

    file(GLOB_RECURSE SPARKLE_WIDGET_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/widget/*.cpp"
    )
    sparkle_add_static_module(sparkle_widget widget ${SPARKLE_WIDGET_SOURCES})
    target_link_libraries(sparkle_widget PUBLIC sparkle_application)

    file(GLOB_RECURSE SPARKLE_WIDGET_RESOURCES
        CONFIGURE_DEPENDS
        RELATIVE "${SPARKLE_RESOURCE_DIR}"
        "${SPARKLE_RESOURCE_DIR}/fonts/*"
        "${SPARKLE_RESOURCE_DIR}/textures/*"
        "${SPARKLE_RESOURCE_DIR}/examples/*"
    )
    list(FILTER SPARKLE_WIDGET_RESOURCES EXCLUDE REGEX "(^|/)\.")
    sparkle_embed_resources(
        TARGET sparkle_widget
        NAME widget
        ROOT "${SPARKLE_RESOURCE_DIR}"
        FILES ${SPARKLE_WIDGET_RESOURCES}
    )

    file(GLOB_RECURSE SPARKLE_ENGINE_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/engine/*.cpp"
    )
    sparkle_add_static_module(sparkle_engine engine ${SPARKLE_ENGINE_SOURCES})
    target_link_libraries(sparkle_engine
        PUBLIC
            sparkle_simulation
            sparkle_gpu
            sparkle_widget
    )

    sparkle_add_interface_module(sparkle_graphics graphics)
    target_link_libraries(sparkle_graphics INTERFACE sparkle_engine)
    target_link_libraries(sparkle_all INTERFACE sparkle_graphics)

    sparkle_add_interface_module(sparkle sparkle)
    target_link_libraries(sparkle INTERFACE sparkle_graphics)
endif()

if(SPARKLE_BUILD_TEST_LIBRARY AND NOT SPARKLE_BUILD_GRAPHICS)
    message(FATAL_ERROR "SPARKLE_BUILD_TEST_LIBRARY requires SPARKLE_BUILD_GRAPHICS=ON")
endif()

if(SPARKLE_BUILD_GRAPHICS AND (SPARKLE_BUILD_TEST_LIBRARY OR SPARKLE_BUILD_TESTS))
    add_subdirectory(tests/SparkleTestLibrary)
endif()

if(SPARKLE_BUILD_TESTS)
    add_subdirectory(tests)
endif()

set(SPARKLE_CORE_COMPILED_TARGETS
    sparkle_asset
    sparkle_container
    sparkle_base
    sparkle_design_pattern
    sparkle_diagnostics
    sparkle_geometry
    sparkle_math
    sparkle_primitive3d
    sparkle_system
    sparkle_type
)
set(SPARKLE_CORE_INTERFACE_TARGETS
    sparkle_context
    sparkle_contract
    sparkle_grid
    sparkle_threading
    sparkle_timing
    sparkle_core
)

install(
    TARGETS ${SPARKLE_CORE_COMPILED_TARGETS} sparkle_network sparkle_simulation
    EXPORT sparkleTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(
    TARGETS ${SPARKLE_CORE_INTERFACE_TARGETS} sparkle_all
    EXPORT sparkleTargets
)

if(SPARKLE_BUILD_GRAPHICS)
    install(
        TARGETS sparkle_platform sparkle_gpu sparkle_application sparkle_widget sparkle_engine
        EXPORT sparkleTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(
        TARGETS sparkle_graphics sparkle
        EXPORT sparkleTargets
    )
endif()

install(
    DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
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
