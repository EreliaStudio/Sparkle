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

file(GLOB_RECURSE SPARKLE_RUNTIME_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/runtime/*.cpp")
sparkle_add_static_module(sparkle_runtime runtime ${SPARKLE_RUNTIME_SOURCES})
target_link_libraries(sparkle_runtime
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
)

file(GLOB_RECURSE SPARKLE_DESIGN_PATTERN_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/design_pattern/*.cpp")
sparkle_add_static_module(sparkle_design_pattern design_pattern ${SPARKLE_DESIGN_PATTERN_SOURCES})
target_link_libraries(sparkle_design_pattern
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
        sparkle_math
        sparkle_type
        sparkle_runtime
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
target_link_libraries(sparkle_system PUBLIC sparkle_container sparkle_base sparkle_runtime)

sparkle_add_interface_module(sparkle_threading threading)
target_link_libraries(sparkle_threading INTERFACE sparkle_contract sparkle_base)

set(SPARKLE_CORE_LEAF_TARGETS
    sparkle_asset
    sparkle_container
    sparkle_contract
    sparkle_base
    sparkle_design_pattern
    sparkle_geometry
    sparkle_math
    sparkle_primitive3d
    sparkle_runtime
    sparkle_system
    sparkle_threading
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
        sparkle_runtime
        sparkle_base
)
if(WIN32)
    target_link_libraries(sparkle_network PRIVATE ws2_32)
endif()

file(GLOB SPARKLE_SIMULATION_CORE_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/*.cpp")
list(REMOVE_ITEM SPARKLE_SIMULATION_CORE_SOURCES
    "${SPARKLE_SOURCE_DIR}/simulation/behaviour2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/behaviour3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/component2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/component3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/entity2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/entity3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/publishable_entity2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/publishable_entity3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/transform2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/transform3d.cpp"
)
sparkle_add_static_module(sparkle_simulation_core simulation_core ${SPARKLE_SIMULATION_CORE_SOURCES})
target_link_libraries(sparkle_simulation_core PUBLIC sparkle_core sparkle_network)

sparkle_add_static_module(sparkle_simulation2d simulation2d
    "${SPARKLE_SOURCE_DIR}/simulation/behaviour2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/component2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/entity2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/publishable_entity2d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/transform2d.cpp"
)
target_link_libraries(sparkle_simulation2d PUBLIC sparkle_simulation_core)

sparkle_add_static_module(sparkle_simulation3d simulation3d
    "${SPARKLE_SOURCE_DIR}/simulation/behaviour3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/component3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/entity3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/publishable_entity3d.cpp"
    "${SPARKLE_SOURCE_DIR}/simulation/transform3d.cpp"
)
target_link_libraries(sparkle_simulation3d PUBLIC sparkle_simulation_core)

file(GLOB_RECURSE SPARKLE_MODEL3D_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/model3d/*.cpp")
sparkle_add_static_module(sparkle_model3d model3d ${SPARKLE_MODEL3D_SOURCES})
target_link_libraries(sparkle_model3d PUBLIC sparkle_core)

file(GLOB SPARKLE_LIGHT_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/light/*.cpp")
sparkle_add_static_module(sparkle_light light ${SPARKLE_LIGHT_SOURCES})
target_link_libraries(sparkle_light PUBLIC sparkle_simulation3d)

file(GLOB SPARKLE_COLLISION_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/collision/*.cpp")
sparkle_add_static_module(sparkle_collision collision ${SPARKLE_COLLISION_SOURCES})
target_link_libraries(sparkle_collision PUBLIC sparkle_simulation3d sparkle_model3d)

file(GLOB SPARKLE_PHYSICS_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/physics/*.cpp")
sparkle_add_static_module(sparkle_physics physics ${SPARKLE_PHYSICS_SOURCES})
target_link_libraries(sparkle_physics PUBLIC sparkle_collision sparkle_simulation3d)

file(GLOB_RECURSE SPARKLE_VOXEL_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/voxel/*.cpp")
sparkle_add_static_module(sparkle_voxel voxel ${SPARKLE_VOXEL_SOURCES})
target_link_libraries(sparkle_voxel PUBLIC sparkle_core sparkle_network)

file(GLOB_RECURSE SPARKLE_WORLD_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/world/*.cpp")
sparkle_add_static_module(sparkle_world world ${SPARKLE_WORLD_SOURCES})
target_link_libraries(sparkle_world PUBLIC sparkle_simulation3d sparkle_voxel)

file(GLOB SPARKLE_SIMULATION_RUNTIME_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/simulation/runtime/*.cpp")
sparkle_add_static_module(sparkle_simulation_runtime simulation_runtime ${SPARKLE_SIMULATION_RUNTIME_SOURCES})
target_link_libraries(sparkle_simulation_runtime PUBLIC sparkle_network sparkle_simulation_core sparkle_collision sparkle_light)

sparkle_add_interface_module(sparkle_simulation simulation)
target_link_libraries(sparkle_simulation INTERFACE
    sparkle_network
    sparkle_simulation_core
    sparkle_simulation2d
    sparkle_simulation3d
    sparkle_model3d
    sparkle_light
    sparkle_collision
    sparkle_physics
    sparkle_voxel
    sparkle_world
    sparkle_simulation_runtime
)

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
    list(FILTER SPARKLE_GPU_RESOURCES EXCLUDE REGEX "(^|/)\\.")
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
    list(FILTER SPARKLE_WIDGET_RESOURCES EXCLUDE REGEX "(^|/)\\.")
    sparkle_embed_resources(
        TARGET sparkle_widget
        NAME widget
        ROOT "${SPARKLE_RESOURCE_DIR}"
        FILES ${SPARKLE_WIDGET_RESOURCES}
    )

    file(GLOB SPARKLE_ENGINE_LIGHTING_SOURCES CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/engine/light/*.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/lighting/*.cpp"
    )
    sparkle_add_static_module(sparkle_engine_lighting engine_lighting ${SPARKLE_ENGINE_LIGHTING_SOURCES})
    target_link_libraries(sparkle_engine_lighting
        PUBLIC
            sparkle_gpu
            sparkle_light
    )

    file(GLOB_RECURSE SPARKLE_RENDERING_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/engine/rendering/*.cpp")
    list(REMOVE_ITEM SPARKLE_RENDERING_SOURCES
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/draw_voxel_command.cpp"
    )
    sparkle_add_static_module(sparkle_rendering rendering ${SPARKLE_RENDERING_SOURCES})
    target_link_libraries(sparkle_rendering
        PUBLIC
            sparkle_application
            sparkle_engine_lighting
            sparkle_gpu
            sparkle_simulation_core
            sparkle_simulation3d
            sparkle_light
            sparkle_collision
    )

    file(GLOB SPARKLE_ENGINE_SHADOW_MAP_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/engine/shadow_map/*.cpp")
    sparkle_add_static_module(sparkle_engine_shadow_map engine_shadow_map ${SPARKLE_ENGINE_SHADOW_MAP_SOURCES})
    target_link_libraries(sparkle_engine_shadow_map
        PUBLIC
            sparkle_engine_lighting
            sparkle_rendering
    )

    sparkle_add_interface_module(sparkle_model3d_rendering model3d_rendering)
    target_link_libraries(sparkle_model3d_rendering INTERFACE
        sparkle_model3d
        sparkle_rendering
        sparkle_simulation3d
    )

    file(GLOB SPARKLE_VOXEL_RENDERING_SOURCES CONFIGURE_DEPENDS "${SPARKLE_SOURCE_DIR}/engine/voxel/*.cpp")
    list(APPEND SPARKLE_VOXEL_RENDERING_SOURCES
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/draw_voxel_command.cpp"
    )
    sparkle_add_static_module(sparkle_voxel_rendering voxel_rendering ${SPARKLE_VOXEL_RENDERING_SOURCES})
    target_link_libraries(sparkle_voxel_rendering
        PUBLIC
            sparkle_engine_lighting
            sparkle_engine_runtime
            sparkle_engine_shadow_map
            sparkle_model3d_rendering
            sparkle_rendering
            sparkle_simulation3d
            sparkle_voxel
            sparkle_world
    )

    sparkle_add_static_module(sparkle_engine_runtime engine_runtime
        "${SPARKLE_SOURCE_DIR}/engine/engine.cpp"
    )
    target_link_libraries(sparkle_engine_runtime
        PUBLIC
            sparkle_engine_lighting
            sparkle_engine_shadow_map
            sparkle_rendering
            sparkle_simulation_core
            sparkle_simulation3d
            sparkle_simulation_runtime
            sparkle_light
    )

    sparkle_add_static_module(sparkle_engine_widget engine_widget
        "${SPARKLE_SOURCE_DIR}/engine/engine_widget.cpp"
    )
    target_link_libraries(sparkle_engine_widget
        PUBLIC
            sparkle_engine_runtime
            sparkle_widget
    )

    sparkle_add_interface_module(sparkle_rendering2d rendering2d)
    target_link_libraries(sparkle_rendering2d INTERFACE
        sparkle_rendering
        sparkle_simulation2d
    )

    sparkle_add_interface_module(sparkle_engine2d engine2d)
    target_link_libraries(sparkle_engine2d INTERFACE
        sparkle_rendering2d
        sparkle_simulation2d
        sparkle_simulation_core
    )

    sparkle_add_interface_module(sparkle_engine3d engine3d)
    target_link_libraries(sparkle_engine3d INTERFACE
        sparkle_collision
        sparkle_engine_lighting
        sparkle_engine_runtime
        sparkle_engine_shadow_map
        sparkle_engine_widget
        sparkle_light
        sparkle_model3d
        sparkle_model3d_rendering
        sparkle_physics
        sparkle_rendering
        sparkle_simulation3d
        sparkle_simulation_core
        sparkle_simulation_runtime
        sparkle_voxel
        sparkle_voxel_rendering
        sparkle_world
    )

    sparkle_add_interface_module(sparkle_engine engine)
    target_link_libraries(sparkle_engine INTERFACE
        sparkle_engine2d
        sparkle_engine3d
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
    sparkle_geometry
    sparkle_math
    sparkle_primitive3d
    sparkle_runtime
    sparkle_system
    sparkle_type
    sparkle_network
    sparkle_simulation_core
    sparkle_simulation2d
    sparkle_simulation3d
    sparkle_model3d
    sparkle_light
    sparkle_collision
    sparkle_physics
    sparkle_voxel
    sparkle_world
    sparkle_simulation_runtime
)
set(SPARKLE_CORE_INTERFACE_TARGETS
    sparkle_contract
    sparkle_threading
    sparkle_core
    sparkle_simulation
    sparkle_all
)

install(
    TARGETS ${SPARKLE_CORE_COMPILED_TARGETS}
    EXPORT sparkleTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(
    TARGETS ${SPARKLE_CORE_INTERFACE_TARGETS}
    EXPORT sparkleTargets
)

if(SPARKLE_BUILD_GRAPHICS)
    install(
        TARGETS
            sparkle_platform
            sparkle_gpu
            sparkle_application
            sparkle_widget
            sparkle_rendering
            sparkle_engine_lighting
            sparkle_engine_shadow_map
            sparkle_voxel_rendering
            sparkle_engine_runtime
            sparkle_engine_widget
        EXPORT sparkleTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(
        TARGETS
            sparkle_model3d_rendering
            sparkle_rendering2d
            sparkle_engine2d
            sparkle_engine3d
            sparkle_engine
            sparkle_graphics
            sparkle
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
