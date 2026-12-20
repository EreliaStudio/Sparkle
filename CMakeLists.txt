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

# Engine modules share the same directory layout in include/ and src/.
# Select graphics-only implementations independently of that layout.
file(GLOB_RECURSE SPARKLE_ENGINE_GRAPHICS_SOURCES
    CONFIGURE_DEPENDS
    "${SPARKLE_SOURCE_DIR}/engine/rendering/*.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/lighting/*.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/shadow_map/*.cpp"
)
list(APPEND SPARKLE_ENGINE_GRAPHICS_SOURCES
    "${SPARKLE_SOURCE_DIR}/engine/light/channel.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/voxel/graphics.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/voxel/model_3d.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/voxel/palette.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/voxel/renderer.cpp"
    "${SPARKLE_SOURCE_DIR}/engine/voxel/rendering_system.cpp"
)

# Layer 1: core — generic utilities only.
file(GLOB_RECURSE SPARKLE_CORE_SOURCES
    CONFIGURE_DEPENDS
    "${SPARKLE_SOURCE_DIR}/asset/*.cpp"
    "${SPARKLE_SOURCE_DIR}/container/*.cpp"
    "${SPARKLE_SOURCE_DIR}/design_pattern/*.cpp"
    "${SPARKLE_SOURCE_DIR}/diagnostics/*.cpp"
    "${SPARKLE_SOURCE_DIR}/geometry/*.cpp"
    "${SPARKLE_SOURCE_DIR}/math/*.cpp"
    "${SPARKLE_SOURCE_DIR}/network/*.cpp"
    "${SPARKLE_SOURCE_DIR}/primitive3d/*.cpp"
    "${SPARKLE_SOURCE_DIR}/system/*.cpp"
    "${SPARKLE_SOURCE_DIR}/type/*.cpp"
)
list(REMOVE_ITEM SPARKLE_CORE_SOURCES
    "${SPARKLE_SOURCE_DIR}/geometry/mesh_intersection.cpp"
)
list(APPEND SPARKLE_CORE_SOURCES
    "${SPARKLE_SOURCE_DIR}/exception.cpp"
    "${SPARKLE_SOURCE_DIR}/file_utils.cpp"
)

add_library(sparkle_core STATIC ${SPARKLE_CORE_SOURCES})
add_library(sparkle::core ALIAS sparkle_core)
sparkle_configure_layer(sparkle_core core)

if(SPARKLE_BUILD_TESTS)
    target_compile_definitions(sparkle_core PUBLIC SPARKLE_ENABLE_GENERATION_PROFILING)
endif()

if(WIN32)
    target_link_libraries(sparkle_core PRIVATE ws2_32)
endif()

# Layer 5: engine — headless engine is always available; graphical engine
# sources and EngineWidget are added when SPARKLE_BUILD_GRAPHICS is enabled.
file(GLOB_RECURSE SPARKLE_ENGINE_HEADLESS_SOURCES
    CONFIGURE_DEPENDS
    "${SPARKLE_SOURCE_DIR}/engine/*.cpp"
)
list(REMOVE_ITEM SPARKLE_ENGINE_HEADLESS_SOURCES ${SPARKLE_ENGINE_GRAPHICS_SOURCES})
list(APPEND SPARKLE_ENGINE_HEADLESS_SOURCES
    "${SPARKLE_SOURCE_DIR}/geometry/mesh_intersection.cpp"
)

add_library(sparkle_engine STATIC ${SPARKLE_ENGINE_HEADLESS_SOURCES})
add_library(sparkle::engine ALIAS sparkle_engine)
sparkle_configure_layer(sparkle_engine engine)
target_link_libraries(sparkle_engine PUBLIC sparkle_core)

add_library(sparkle_all INTERFACE)
add_library(sparkle::all ALIAS sparkle_all)
target_link_libraries(sparkle_all INTERFACE sparkle_engine)
set_target_properties(sparkle_all PROPERTIES EXPORT_NAME all)

if(SPARKLE_BUILD_GRAPHICS)
    find_package(GLEW REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Stb REQUIRED)

    add_subdirectory(tools/resource_builder)
    include(cmake/EmbedResources.cmake)

    # Layer 2: gpu — OpenGL/GPU resources, Windows surfaces and the basic
    # render snapshot/command infrastructure required by application and widgets.
    file(GLOB_RECURSE SPARKLE_GPU_GRAPHICS_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/graphics/*.cpp"
    )
    set(SPARKLE_GPU_SURFACE_SOURCES
        "${SPARKLE_SOURCE_DIR}/core/window_surface.cpp"
        "${SPARKLE_SOURCE_DIR}/core/window_surface_render_target.cpp"
    )
    set(SPARKLE_GPU_RENDERING_SOURCES
        "${SPARKLE_SOURCE_DIR}/engine/rendering/render_snapshot.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/render_pass.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/clear_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/draw_color_mesh_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/draw_font_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/draw_texture_mesh_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/image_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/nine_slice_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/render_to_framebuffer_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/scissor_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/sprite_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/text_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/viewport_render_command.cpp"
        "${SPARKLE_SOURCE_DIR}/engine/rendering/command/viewport_uniform_render_command.cpp"
    )

    add_library(sparkle_gpu STATIC
        ${SPARKLE_GPU_GRAPHICS_SOURCES}
        ${SPARKLE_GPU_SURFACE_SOURCES}
        ${SPARKLE_GPU_RENDERING_SOURCES}
    )
    add_library(sparkle::gpu ALIAS sparkle_gpu)
    sparkle_configure_layer(sparkle_gpu gpu)
    target_compile_definitions(sparkle_gpu PUBLIC
        UNICODE
        _UNICODE
        NOMINMAX
    )
    target_include_directories(sparkle_gpu PRIVATE ${Stb_INCLUDE_DIR})
    target_link_libraries(sparkle_gpu
        PUBLIC
            sparkle_core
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

    # Layer 3: application — application runtimes, windows, events, input
    # and the base Widget class used by Window::State.
    file(GLOB_RECURSE SPARKLE_APPLICATION_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/core/*.cpp"
        "${SPARKLE_SOURCE_DIR}/input/*.cpp"
    )
    list(REMOVE_ITEM SPARKLE_APPLICATION_SOURCES ${SPARKLE_GPU_SURFACE_SOURCES})
    list(APPEND SPARKLE_APPLICATION_SOURCES
        "${SPARKLE_SOURCE_DIR}/ui/widget.cpp"
    )

    add_library(sparkle_application STATIC ${SPARKLE_APPLICATION_SOURCES})
    add_library(sparkle::application ALIAS sparkle_application)
    sparkle_configure_layer(sparkle_application application)
    target_link_libraries(sparkle_application PUBLIC sparkle_gpu)
    if(WIN32)
        target_link_libraries(sparkle_application PRIVATE user32)
    endif()

    # Layer 4: widget — all UI widgets except EngineWidget, plus the custom
    # default style and its embedded resources.
    file(GLOB_RECURSE SPARKLE_WIDGET_SOURCES
        CONFIGURE_DEPENDS
        "${SPARKLE_SOURCE_DIR}/ui/*.cpp"
    )
    list(REMOVE_ITEM SPARKLE_WIDGET_SOURCES
        "${SPARKLE_SOURCE_DIR}/ui/widget.cpp"
        "${SPARKLE_SOURCE_DIR}/ui/widget/engine_widget.cpp"
    )

    add_library(sparkle_widget STATIC ${SPARKLE_WIDGET_SOURCES})
    add_library(sparkle::widget ALIAS sparkle_widget)
    sparkle_configure_layer(sparkle_widget widget)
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

    # Add the graphical engine sources and EngineWidget to the engine layer.
    list(REMOVE_ITEM SPARKLE_ENGINE_GRAPHICS_SOURCES ${SPARKLE_GPU_RENDERING_SOURCES})
    target_sources(sparkle_engine PRIVATE
        ${SPARKLE_ENGINE_GRAPHICS_SOURCES}
        "${SPARKLE_SOURCE_DIR}/ui/widget/engine_widget.cpp"
    )
    target_link_libraries(sparkle_engine PUBLIC sparkle_widget)
    add_dependencies(sparkle_engine sparkle_gpu)

    # Legacy umbrella target for the complete graphical library.
    add_library(sparkle INTERFACE)
    add_library(sparkle::sparkle ALIAS sparkle)
    target_link_libraries(sparkle INTERFACE sparkle_engine)
    set_target_properties(sparkle PROPERTIES EXPORT_NAME sparkle)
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

install(
    TARGETS sparkle_core sparkle_engine
    EXPORT sparkleTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(
    TARGETS sparkle_all
    EXPORT sparkleTargets
)

if(SPARKLE_BUILD_GRAPHICS)
    install(
        TARGETS
            sparkle_gpu
            sparkle_application
            sparkle_widget
        EXPORT sparkleTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(
        TARGETS sparkle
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
