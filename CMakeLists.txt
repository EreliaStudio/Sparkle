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

set(SPARKLE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(SPARKLE_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(SPARKLE_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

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
    if(WIN32)
        target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX)
    endif()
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

# ---------------------------------------------------------------------------
# Core — portable foundations (no OS or GPU dependency)
# ---------------------------------------------------------------------------

sparkle_add_static_module(sparkle_core_base core::base
    "src/core/base/exception.cpp"
    "src/core/base/file_utils.cpp"
    "src/core/base/uuid.cpp"
)

sparkle_add_static_module(sparkle_core_container core::container
    "src/core/container/json/json_object.cpp"
    "src/core/container/json/json_reader.cpp"
)
target_link_libraries(sparkle_core_container PUBLIC sparkle_core_base)

sparkle_add_static_module(sparkle_core_math core::math
    "src/core/math/perlin.cpp"
    "src/core/math/quaternion.cpp"
    "src/core/math/rect2d.cpp"
)
target_link_libraries(sparkle_core_math PUBLIC sparkle_core_base sparkle_core_container)

sparkle_add_static_module(sparkle_core_runtime core::runtime
    "src/core/runtime/exception_logging.cpp"
    "src/core/runtime/logger.cpp"
    "src/core/runtime/profiler.cpp"
)
target_link_libraries(sparkle_core_runtime PUBLIC sparkle_core_base sparkle_core_container)

sparkle_add_static_module(sparkle_core_patterns core::patterns
    "src/core/patterns/publishable.cpp"
    "src/core/patterns/trait/activable_trait.cpp"
    "src/core/patterns/trait/name_trait.cpp"
    "src/core/patterns/trait/resizeable_trait.cpp"
    "src/core/patterns/trait/versioned_trait.cpp"
)
target_link_libraries(sparkle_core_patterns
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_math
        sparkle_core_runtime
)

sparkle_add_static_module(sparkle_core_geometry core::geometry
    "src/core/geometry/bvh.cpp"
    "src/core/geometry/camera_3d.cpp"
    "src/core/geometry/mesh_bvh.cpp"
    "src/core/geometry/mesh_optimizer.cpp"
    "src/core/geometry/primitive/mesh.cpp"
)
target_link_libraries(sparkle_core_geometry
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_math
)

sparkle_add_interface_module(sparkle_core_threading core::threading)
target_link_libraries(sparkle_core_threading INTERFACE sparkle_core_base)

sparkle_add_static_module(sparkle_core_asset core::asset
    "src/core/asset/manager.cpp"
)
target_link_libraries(sparkle_core_asset PUBLIC sparkle_core_base sparkle_core_container)

sparkle_add_static_module(sparkle_core_cli core::cli
    "src/core/cli/argument_parser.cpp"
    "src/core/cli/command_parser.cpp"
    "src/core/cli/translator.cpp"
)
target_link_libraries(sparkle_core_cli
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_runtime
)

sparkle_add_interface_module(sparkle_core core)
target_link_libraries(sparkle_core INTERFACE
    sparkle_core_asset
    sparkle_core_base
    sparkle_core_cli
    sparkle_core_container
    sparkle_core_geometry
    sparkle_core_math
    sparkle_core_patterns
    sparkle_core_runtime
    sparkle_core_threading
)

# ---------------------------------------------------------------------------
# Kernel — OS and platform abstraction
# ---------------------------------------------------------------------------

sparkle_add_static_module(sparkle_kernel_network kernel::network
    "src/kernel/network/internal/socket.cpp"
)
target_link_libraries(sparkle_kernel_network PUBLIC sparkle_core)
if(WIN32)
    target_link_libraries(sparkle_kernel_network PRIVATE ws2_32)
endif()

if(SPARKLE_BUILD_GRAPHICS)
    find_package(GLEW REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Stb REQUIRED)

    add_subdirectory(tools/resource_builder)
    include(cmake/EmbedResources.cmake)

    sparkle_add_static_module(sparkle_kernel_window kernel::window
        "src/kernel/window/win32/window.cpp"
    )
    target_link_libraries(sparkle_kernel_window PUBLIC sparkle_core)
    if(WIN32)
        target_link_libraries(sparkle_kernel_window PRIVATE user32)
    endif()

    sparkle_add_static_module(sparkle_kernel_event kernel::event
        "src/kernel/event/win32/message_queue.cpp"
        "src/kernel/event/win32/wake_event.cpp"
    )
    target_link_libraries(sparkle_kernel_event PUBLIC sparkle_core)
    if(WIN32)
        target_link_libraries(sparkle_kernel_event PRIVATE user32)
    endif()

    sparkle_add_static_module(sparkle_kernel_opengl kernel::opengl
        "src/kernel/opengl/win32/context.cpp"
    )
    target_link_libraries(sparkle_kernel_opengl
        PUBLIC
            sparkle_core
            sparkle_kernel_window
            GLEW::GLEW
            OpenGL::GL
    )
    if(WIN32)
        target_link_libraries(sparkle_kernel_opengl PRIVATE user32 gdi32)
    endif()

    sparkle_add_static_module(sparkle_kernel_clipboard kernel::clipboard
        "src/kernel/clipboard/win32/clipboard.cpp"
    )
    target_link_libraries(sparkle_kernel_clipboard PUBLIC sparkle_core)
    if(WIN32)
        target_link_libraries(sparkle_kernel_clipboard PRIVATE user32)
    endif()
endif()

sparkle_add_interface_module(sparkle_kernel kernel)
target_link_libraries(sparkle_kernel INTERFACE sparkle_kernel_network)
if(SPARKLE_BUILD_GRAPHICS)
    target_link_libraries(sparkle_kernel INTERFACE
        sparkle_kernel_clipboard
        sparkle_kernel_event
        sparkle_kernel_opengl
        sparkle_kernel_window
    )
endif()

# ---------------------------------------------------------------------------
# Headless engine modules
# ---------------------------------------------------------------------------

sparkle_add_static_module(sparkle_engine_network engine::network
    "src/engine/network/client.cpp"
    "src/engine/network/connection.cpp"
    "src/engine/network/internal/acknowledgment_deadlines.cpp"
    "src/engine/network/internal/client_handshake.cpp"
    "src/engine/network/internal/client_reception.cpp"
    "src/engine/network/internal/client_session.cpp"
    "src/engine/network/internal/client_transmission.cpp"
    "src/engine/network/internal/command_budget.cpp"
    "src/engine/network/internal/exception_reporting.cpp"
    "src/engine/network/internal/handshake.cpp"
    "src/engine/network/internal/handshake_deadline.cpp"
    "src/engine/network/internal/outgoing_reservation.cpp"
    "src/engine/network/internal/page_reassembler.cpp"
    "src/engine/network/internal/page_scheduler.cpp"
    "src/engine/network/internal/reassembly_budget.cpp"
    "src/engine/network/internal/retired_transfer_ids.cpp"
    "src/engine/network/internal/server_backend.cpp"
    "src/engine/network/internal/server_backend_epoll.cpp"
    "src/engine/network/internal/server_backend_iocp.cpp"
    "src/engine/network/internal/server_handshake.cpp"
    "src/engine/network/internal/server_send_batch.cpp"
    "src/engine/network/internal/transfer_reception.cpp"
    "src/engine/network/internal/transfer_response.cpp"
    "src/engine/network/internal/transfer_sender.cpp"
    "src/engine/network/local_node.cpp"
    "src/engine/network/message.cpp"
    "src/engine/network/node_router.cpp"
    "src/engine/network/remote_node.cpp"
    "src/engine/network/remote_node_endpoint.cpp"
    "src/engine/network/server.cpp"
    "src/engine/network/transfer.cpp"
)
target_link_libraries(sparkle_engine_network
    PUBLIC
        sparkle_core
        sparkle_kernel_network
)
if(WIN32)
    target_link_libraries(sparkle_engine_network PRIVATE ws2_32)
endif()

sparkle_add_static_module(sparkle_engine_ecs engine::ecs
    "src/engine/ecs/behaviour.cpp"
    "src/engine/ecs/client_entity_hierarchy.cpp"
    "src/engine/ecs/component.cpp"
    "src/engine/ecs/entity.cpp"
    "src/engine/ecs/entity_attachment.cpp"
    "src/engine/ecs/entity_hierarchy.cpp"
    "src/engine/ecs/publishable_behaviour.cpp"
    "src/engine/ecs/publishable_component.cpp"
    "src/engine/ecs/publishable_entity.cpp"
    "src/engine/ecs/server_entity_hierarchy.cpp"
    "src/engine/ecs/services.cpp"
    "src/engine/ecs/simulation.cpp"
    "src/engine/ecs/system.cpp"
)
target_link_libraries(sparkle_engine_ecs
    PUBLIC
        sparkle_core
        sparkle_engine_network
)

sparkle_add_static_module(sparkle_engine_ecs2d engine::ecs2d
    "src/engine/ecs2d/behaviour2d.cpp"
    "src/engine/ecs2d/component2d.cpp"
    "src/engine/ecs2d/entity2d.cpp"
    "src/engine/ecs2d/publishable_entity2d.cpp"
    "src/engine/ecs2d/transform2d.cpp"
)
target_link_libraries(sparkle_engine_ecs2d PUBLIC sparkle_engine_ecs)

sparkle_add_static_module(sparkle_engine_ecs3d engine::ecs3d
    "src/engine/ecs3d/behaviour3d.cpp"
    "src/engine/ecs3d/component3d.cpp"
    "src/engine/ecs3d/entity3d.cpp"
    "src/engine/ecs3d/publishable_entity3d.cpp"
    "src/engine/ecs3d/transform3d.cpp"
)
target_link_libraries(sparkle_engine_ecs3d PUBLIC sparkle_engine_ecs)

sparkle_add_static_module(sparkle_engine_model3d engine::model3d
    "src/engine/model3d/animation.cpp"
    "src/engine/model3d/animator.cpp"
    "src/engine/model3d/blueprint.cpp"
    "src/engine/model3d/blueprint_element.cpp"
    "src/engine/model3d/object_attachment_node.cpp"
    "src/engine/model3d/object_base.cpp"
)
target_link_libraries(sparkle_engine_model3d PUBLIC sparkle_core)

sparkle_add_static_module(sparkle_engine_collision engine::collision
    "src/engine/collision/angular_shape_cast.cpp"
    "src/engine/collision/angular_shape_cast_service.cpp"
    "src/engine/collision/collider.cpp"
    "src/engine/collision/collider_contacts.cpp"
    "src/engine/collision/collider_query_service.cpp"
    "src/engine/collision/composite_collider.cpp"
    "src/engine/collision/intersection_service.cpp"
    "src/engine/collision/mesh_collider.cpp"
    "src/engine/collision/mesh_contact.cpp"
    "src/engine/collision/mesh_intersection.cpp"
    "src/engine/collision/model_3d_collider.cpp"
    "src/engine/collision/penetration_solver.cpp"
    "src/engine/collision/raycast_service.cpp"
    "src/engine/collision/shape_cast_service.cpp"
)
target_link_libraries(sparkle_engine_collision
    PUBLIC
        sparkle_core
        sparkle_engine_ecs
        sparkle_engine_ecs3d
        sparkle_engine_model3d
)

sparkle_add_static_module(sparkle_engine_physics engine::physics
    "src/engine/physics/physics_component3d.cpp"
    "src/engine/physics/physics_system3d.cpp"
)
target_link_libraries(sparkle_engine_physics
    PUBLIC
        sparkle_engine_collision
        sparkle_engine_ecs
        sparkle_engine_ecs3d
)

sparkle_add_static_module(sparkle_engine_light engine::light
    "src/engine/light/channel.cpp"
    "src/engine/light/contributor.cpp"
    "src/engine/light/directional.cpp"
    "src/engine/light/frustum.cpp"
    "src/engine/light/point.cpp"
    "src/engine/light/prioritizer.cpp"
    "src/engine/light/spot.cpp"
)
target_link_libraries(sparkle_engine_light
    PUBLIC
        sparkle_core
        sparkle_engine_ecs
        sparkle_engine_ecs3d
)

sparkle_add_static_module(sparkle_engine_voxel engine::voxel
    "src/engine/voxel/cell.cpp"
    "src/engine/voxel/definition.cpp"
    "src/engine/voxel/definition_builder.cpp"
    "src/engine/voxel/definition_registry.cpp"
    "src/engine/voxel/geometry.cpp"
    "src/engine/voxel/mesher.cpp"
    "src/engine/voxel/occlusion/algorithm.cpp"
    "src/engine/voxel/occlusion/cache.cpp"
    "src/engine/voxel/occlusion/result.cpp"
    "src/engine/voxel/prefab.cpp"
    "src/engine/voxel/shape.cpp"
    "src/engine/voxel/shape_registry.cpp"
    "src/engine/voxel/volume.cpp"
    "src/engine/voxel/volume_packed_cell.cpp"
)
target_link_libraries(sparkle_engine_voxel
    PUBLIC
        sparkle_core
        sparkle_engine_network
)

sparkle_add_static_module(sparkle_engine_world engine::world
    "src/engine/world/chunk_interest.cpp"
    "src/engine/world/prefab_distribution.cpp"
    "src/engine/world/world_observer.cpp"
)
target_link_libraries(sparkle_engine_world
    PUBLIC
        sparkle_core
        sparkle_engine_collision
        sparkle_engine_ecs
        sparkle_engine_ecs3d
        sparkle_engine_physics
        sparkle_engine_voxel
)

sparkle_add_static_module(sparkle_engine_runtime engine::runtime
    "src/engine/runtime/simulation_runtime.cpp"
)
target_link_libraries(sparkle_engine_runtime
    PUBLIC
        sparkle_core
        sparkle_engine_collision
        sparkle_engine_ecs
        sparkle_engine_light
        sparkle_engine_network
)

# ---------------------------------------------------------------------------
# Graphics modules (GPU, application, graphical engine and UI)
# ---------------------------------------------------------------------------

if(SPARKLE_BUILD_GRAPHICS)
    sparkle_add_static_module(sparkle_gpu_opengl gpu::opengl
        "src/gpu/opengl/buffer_gpu_resource.cpp"
        "src/gpu/opengl/framebuffer.cpp"
        "src/gpu/opengl/gpu_resource.cpp"
        "src/gpu/opengl/gpu_resource_collection.cpp"
        "src/gpu/opengl/index_buffer.cpp"
        "src/gpu/opengl/mesh_buffer.cpp"
        "src/gpu/opengl/program.cpp"
        "src/gpu/opengl/sampler.cpp"
        "src/gpu/opengl/shader_storage_buffer.cpp"
        "src/gpu/opengl/state.cpp"
        "src/gpu/opengl/texture.cpp"
        "src/gpu/opengl/texture_factory.cpp"
        "src/gpu/opengl/uniform_buffer.cpp"
        "src/gpu/opengl/vertex_array.cpp"
        "src/gpu/opengl/vertex_buffer.cpp"
        "src/gpu/opengl/vertex_layout.cpp"
        "src/gpu/opengl/vertex_layouts.cpp"
    )
    target_link_libraries(sparkle_gpu_opengl
        PUBLIC
            sparkle_core
            sparkle_gpu_resources
            sparkle_gpu_rendering
            sparkle_kernel_opengl
            GLEW::GLEW
            OpenGL::GL
    )
    if(WIN32)
        target_link_libraries(sparkle_gpu_opengl PRIVATE user32)
    endif()

    sparkle_add_static_module(sparkle_gpu_resources gpu::resources
        "src/gpu/resources/font.cpp"
        "src/gpu/resources/font_true_type.cpp"
        "src/gpu/resources/image.cpp"
        "src/gpu/resources/material.cpp"
        "src/gpu/resources/material_factory.cpp"
        "src/gpu/resources/palette.cpp"
        "src/gpu/resources/sprite_sheet.cpp"
        "src/gpu/resources/sprite_sheet_factory.cpp"
    )
    target_include_directories(sparkle_gpu_resources PRIVATE ${Stb_INCLUDE_DIR})
    target_link_libraries(sparkle_gpu_resources
        PUBLIC
            sparkle_core
            sparkle_gpu_opengl
            GLEW::GLEW
            OpenGL::GL
    )

    sparkle_embed_resources(
        TARGET sparkle_gpu_resources
        NAME gpu
        ROOT "${SPARKLE_RESOURCE_DIR}"
        PUBLIC
        FILES
            "shaders/color_mesh_3d.frag.glsl"
            "shaders/color_mesh_3d.vert.glsl"
            "shaders/draw_color_mesh.frag.glsl"
            "shaders/draw_color_mesh.vert.glsl"
            "shaders/draw_font.frag.glsl"
            "shaders/draw_font.vert.glsl"
            "shaders/draw_texture_mesh.frag.glsl"
            "shaders/draw_texture_mesh.vert.glsl"
            "shaders/engine_view_composition.frag.glsl"
            "shaders/nine_slice.frag.glsl"
            "shaders/nine_slice.vert.glsl"
            "shaders/ray.frag.glsl"
            "shaders/ray.vert.glsl"
            "shaders/shadow_depth.frag.glsl"
            "shaders/shadow_depth.vert.glsl"
            "shaders/shape_cast.vert.glsl"
            "shaders/skybox.frag.glsl"
            "shaders/skybox.vert.glsl"
            "shaders/voxel_opaque.frag.glsl"
            "shaders/voxel_opaque.vert.glsl"
    )

    sparkle_add_static_module(sparkle_gpu_rendering gpu::rendering
        "src/gpu/rendering/command/clear_render_command.cpp"
        "src/gpu/rendering/command/draw_color_mesh_render_command.cpp"
        "src/gpu/rendering/command/draw_font_render_command.cpp"
        "src/gpu/rendering/command/draw_texture_mesh_render_command.cpp"
        "src/gpu/rendering/command/image_render_command.cpp"
        "src/gpu/rendering/command/nine_slice_render_command.cpp"
        "src/gpu/rendering/command/render_to_framebuffer_command.cpp"
        "src/gpu/rendering/command/scissor_render_command.cpp"
        "src/gpu/rendering/command/sprite_render_command.cpp"
        "src/gpu/rendering/command/text_render_command.cpp"
        "src/gpu/rendering/command/viewport_render_command.cpp"
        "src/gpu/rendering/command/viewport_uniform_render_command.cpp"
        "src/gpu/rendering/render_pass.cpp"
        "src/gpu/rendering/render_snapshot.cpp"
        "src/gpu/rendering/window_surface.cpp"
        "src/gpu/rendering/window_surface_render_target.cpp"
    )
    target_link_libraries(sparkle_gpu_rendering
        PUBLIC
            sparkle_core
            sparkle_gpu_opengl
            sparkle_gpu_resources
            sparkle_kernel_window
            sparkle_kernel_opengl
            GLEW::GLEW
            OpenGL::GL
    )
    if(WIN32)
        target_link_libraries(sparkle_gpu_rendering PRIVATE user32)
    endif()

    sparkle_add_interface_module(sparkle_gpu gpu)
    target_link_libraries(sparkle_gpu INTERFACE
        sparkle_gpu_opengl
        sparkle_gpu_resources
        sparkle_gpu_rendering
    )

    sparkle_add_static_module(sparkle_application_input application::input
        "src/application/input/keyboard.cpp"
        "src/application/input/mouse.cpp"
    )
    target_link_libraries(sparkle_application_input PUBLIC sparkle_core_math)

    sparkle_add_static_module(sparkle_application_event application::event
        "src/application/event/event.cpp"
        "src/application/event/event_dispatcher.cpp"
    )
    target_link_libraries(sparkle_application_event
        PUBLIC
            sparkle_application_input
            sparkle_application_window
            sparkle_core
            sparkle_gpu_rendering
    )

    sparkle_add_static_module(sparkle_application_widget application::widget
        "src/application/widget/widget.cpp"
    )
    target_link_libraries(sparkle_application_widget
        PUBLIC
            sparkle_application_event
            sparkle_application_window
            sparkle_core
            sparkle_gpu_rendering
            sparkle_gpu_resources
    )

    sparkle_add_static_module(sparkle_application_window application::window
        "src/application/window/window.cpp"
        "src/application/window/window_native.cpp"
        "src/application/window/window_state.cpp"
    )
    target_link_libraries(sparkle_application_window
        PUBLIC
            sparkle_application_input
            sparkle_application_widget
            sparkle_core
            sparkle_gpu_rendering
            sparkle_kernel_window
    )

    sparkle_add_static_module(sparkle_application_runtime application::runtime
        "src/application/runtime/application.cpp"
        "src/application/runtime/application_impl.cpp"
        "src/application/runtime/application_platform_runtime.cpp"
        "src/application/runtime/application_render_runtime.cpp"
        "src/application/runtime/application_update_runtime.cpp"
    )
    target_link_libraries(sparkle_application_runtime
        PUBLIC
            sparkle_application_event
            sparkle_application_input
            sparkle_application_widget
            sparkle_application_window
            sparkle_core
            sparkle_gpu_rendering
            sparkle_kernel_event
            sparkle_kernel_opengl
            sparkle_kernel_window
    )

    sparkle_add_interface_module(sparkle_application_clipboard application::clipboard)
    target_link_libraries(sparkle_application_clipboard INTERFACE sparkle_kernel_clipboard)

    sparkle_add_interface_module(sparkle_application application)
    target_link_libraries(sparkle_application INTERFACE
        sparkle_application_clipboard
        sparkle_application_event
        sparkle_application_input
        sparkle_application_runtime
        sparkle_application_widget
        sparkle_application_window
    )

    sparkle_add_static_module(sparkle_engine_lighting engine::lighting
        "src/engine/light/system.cpp"
    )
    target_link_libraries(sparkle_engine_lighting
        PUBLIC
            sparkle_engine_light
            sparkle_engine_shadow
            sparkle_gpu_opengl
            sparkle_gpu_rendering
    )

    sparkle_add_static_module(sparkle_engine_backend engine::backend
        "src/engine/backend/command/camera_uniform_render_command.cpp"
        "src/engine/backend/command/draw_engine_view_command.cpp"
        "src/engine/backend/command/engine_view_composition_command.cpp"
        "src/engine/backend/command/engine_view_pass_command.cpp"
        "src/engine/backend/command/execute_engine_view_command.cpp"
    )
    target_link_libraries(sparkle_engine_backend
        PUBLIC
            sparkle_core
            sparkle_engine_ecs
            sparkle_engine_ecs3d
            sparkle_engine_rendering
            sparkle_gpu_opengl
            sparkle_gpu_rendering
            sparkle_gpu_resources
    )

    sparkle_add_static_module(sparkle_engine_shadow engine::shadow
        "src/engine/shadow/contributor.cpp"
        "src/engine/shadow/projection.cpp"
        "src/engine/shadow/rendering_system.cpp"
        "src/engine/shadow/result_collection.cpp"
    )
    target_link_libraries(sparkle_engine_shadow
        PUBLIC
            sparkle_core
            sparkle_engine_ecs
            sparkle_engine_ecs3d
            sparkle_engine_light
            sparkle_engine_lighting
            sparkle_engine_rendering
            sparkle_gpu_opengl
            sparkle_gpu_rendering
            sparkle_gpu_resources
    )

    sparkle_add_static_module(sparkle_engine_rendering engine::rendering
        "src/engine/rendering/3d/bounding_box_renderer.cpp"
        "src/engine/rendering/3d/collider_renderer.cpp"
        "src/engine/rendering/3d/color_mesh_3d_renderer.cpp"
        "src/engine/rendering/3d/command/draw_skybox_command.cpp"
        "src/engine/rendering/3d/line_renderer_3d.cpp"
        "src/engine/rendering/3d/ray_renderer.cpp"
        "src/engine/rendering/3d/shape_cast_renderer.cpp"
        "src/engine/rendering/3d/skybox.cpp"
        "src/engine/rendering/3d/transform_gizmo_3d.cpp"
        "src/engine/rendering/ambient_light.cpp"
        "src/engine/rendering/camera_component3d.cpp"
        "src/engine/rendering/engine_view.cpp"
        "src/engine/rendering/voxel/draw_voxel_command.cpp"
        "src/engine/rendering/voxel/graphics.cpp"
        "src/engine/rendering/voxel/model_3d.cpp"
        "src/engine/rendering/voxel/palette.cpp"
        "src/engine/rendering/voxel/renderer.cpp"
        "src/engine/rendering/voxel/rendering_system.cpp"
    )
    target_link_libraries(sparkle_engine_rendering
        PUBLIC
            sparkle_application_event
            sparkle_core
            sparkle_engine_backend
            sparkle_engine_collision
            sparkle_engine_ecs
            sparkle_engine_ecs2d
            sparkle_engine_ecs3d
            sparkle_engine_engine_runtime
            sparkle_engine_light
            sparkle_engine_lighting
            sparkle_engine_model3d
            sparkle_engine_shadow
            sparkle_engine_voxel
            sparkle_engine_world
            sparkle_gpu_opengl
            sparkle_gpu_rendering
            sparkle_gpu_resources
    )

    sparkle_add_static_module(sparkle_engine_engine_runtime engine::engine_runtime
        "src/engine/engine_runtime/engine.cpp"
    )
    target_link_libraries(sparkle_engine_engine_runtime
        PUBLIC
            sparkle_core
            sparkle_engine_backend
            sparkle_engine_ecs
            sparkle_engine_ecs3d
            sparkle_engine_light
            sparkle_engine_lighting
            sparkle_engine_rendering
            sparkle_engine_runtime
            sparkle_engine_shadow
            sparkle_gpu_rendering
    )

    sparkle_add_static_module(sparkle_engine_engine_widget engine::engine_widget
        "src/engine/engine_widget/engine_widget.cpp"
    )
    target_link_libraries(sparkle_engine_engine_widget
        PUBLIC
            sparkle_application_input
            sparkle_application_widget
            sparkle_core
            sparkle_engine_backend
            sparkle_engine_engine_runtime
            sparkle_gpu_rendering
    )

    sparkle_add_static_module(sparkle_ui_layout ui::layout
        "src/ui/layout/form_layout.cpp"
        "src/ui/layout/grid_layout.cpp"
        "src/ui/layout/layout.cpp"
    )
    target_link_libraries(sparkle_ui_layout
        PUBLIC
            sparkle_application_widget
            sparkle_core
    )

    sparkle_add_static_module(sparkle_ui_style ui::style
        "src/ui/style/widget_style.cpp"
    )
    target_link_libraries(sparkle_ui_style
        PUBLIC
            sparkle_application_widget
            sparkle_gpu_resources
    )
    sparkle_embed_resources(
        TARGET sparkle_ui_style
        NAME widget
        ROOT "${SPARKLE_RESOURCE_DIR}"
        PUBLIC
        FILES
            "fonts/LICENSE-Liberation.txt"
            "fonts/liberation_sans_regular.ttf"
            "textures/default_break.png"
            "textures/default_iconset.png"
            "textures/default_iconset_16.png"
            "textures/default_iconset_8.png"
            "textures/default_nine_slice.png"
            "textures/default_nine_slice_dark.png"
            "textures/default_nine_slice_darker.png"
            "textures/default_nine_slice_light.png"
            "textures/default_slider_body.png"
            "textures/default_toggle_switch_nine_slice.png"
            "textures/default_toggle_switch_off_background.png"
            "textures/default_toggle_switch_on_background.png"
            "textures/default_toggle_switch_thumb_nine_slice.png"
            "examples/hello.txt"
    )

    sparkle_add_static_module(sparkle_ui_view ui::view
        "src/ui/view/text_model_view.cpp"
    )
    target_link_libraries(sparkle_ui_view
        PUBLIC
            sparkle_application_widget
            sparkle_core
            sparkle_gpu_resources
            sparkle_ui_widget
    )

    sparkle_add_static_module(sparkle_ui_widget ui::widget
        "src/ui/widget/animation_label.cpp"
        "src/ui/widget/check_box.cpp"
        "src/ui/widget/checkable_icon_button.cpp"
        "src/ui/widget/combo_box.cpp"
        "src/ui/widget/command_panel.cpp"
        "src/ui/widget/container_widget.cpp"
        "src/ui/widget/debug_overlay.cpp"
        "src/ui/widget/dynamic_text_label.cpp"
        "src/ui/widget/icon_button.cpp"
        "src/ui/widget/image_label.cpp"
        "src/ui/widget/interface_window.cpp"
        "src/ui/widget/menu_bar.cpp"
        "src/ui/widget/message_box.cpp"
        "src/ui/widget/panel.cpp"
        "src/ui/widget/popup_widget.cpp"
        "src/ui/widget/progress_bar.cpp"
        "src/ui/widget/prompt_panel.cpp"
        "src/ui/widget/push_button.cpp"
        "src/ui/widget/radio_button.cpp"
        "src/ui/widget/scalable_widget.cpp"
        "src/ui/widget/screen.cpp"
        "src/ui/widget/scroll_area.cpp"
        "src/ui/widget/scroll_bar.cpp"
        "src/ui/widget/slider_bar.cpp"
        "src/ui/widget/spacer_widget.cpp"
        "src/ui/widget/tab_widget.cpp"
        "src/ui/widget/text_area.cpp"
        "src/ui/widget/text_edit.cpp"
        "src/ui/widget/text_label.cpp"
        "src/ui/widget/toggle_switch.cpp"
        "src/ui/widget/tooltip.cpp"
    )
    target_link_libraries(sparkle_ui_widget
        PUBLIC
            sparkle_application_clipboard
            sparkle_application_input
            sparkle_application_widget
            sparkle_core
            sparkle_gpu_opengl
            sparkle_gpu_rendering
            sparkle_gpu_resources
            sparkle_ui_layout
            sparkle_ui_style
            sparkle_ui_view
    )

    sparkle_add_interface_module(sparkle_ui ui)
    target_link_libraries(sparkle_ui INTERFACE
        sparkle_ui_layout
        sparkle_ui_style
        sparkle_ui_view
        sparkle_ui_widget
    )
endif()

# ---------------------------------------------------------------------------
# Umbrella targets and compatibility aliases
# ---------------------------------------------------------------------------

sparkle_add_interface_module(sparkle_engine_headless engine::headless)
target_link_libraries(sparkle_engine_headless INTERFACE
    sparkle_engine_collision
    sparkle_engine_ecs
    sparkle_engine_ecs2d
    sparkle_engine_ecs3d
    sparkle_engine_light
    sparkle_engine_model3d
    sparkle_engine_network
    sparkle_engine_physics
    sparkle_engine_runtime
    sparkle_engine_voxel
    sparkle_engine_world
)

sparkle_add_interface_module(sparkle_engine engine)
target_link_libraries(sparkle_engine INTERFACE sparkle_engine_headless)
if(SPARKLE_BUILD_GRAPHICS)
    target_link_libraries(sparkle_engine INTERFACE
        sparkle_engine_backend
        sparkle_engine_engine_runtime
        sparkle_engine_engine_widget
        sparkle_engine_lighting
        sparkle_engine_rendering
        sparkle_engine_shadow
    )
endif()

sparkle_add_interface_module(sparkle_simulation simulation)
target_link_libraries(sparkle_simulation INTERFACE
    sparkle_core
    sparkle_kernel_network
    sparkle_engine_headless
)

sparkle_add_interface_module(sparkle_no_gpu no-gpu)
target_link_libraries(sparkle_no_gpu INTERFACE
    sparkle_core
    sparkle_kernel_network
    sparkle_engine_headless
)
sparkle_add_interface_module(sparkle_no_gpu_alias no_gpu)
target_link_libraries(sparkle_no_gpu_alias INTERFACE sparkle_no_gpu)

sparkle_add_interface_module(sparkle_all all)
target_link_libraries(sparkle_all INTERFACE sparkle_no_gpu)

if(SPARKLE_BUILD_GRAPHICS)
    sparkle_add_interface_module(sparkle_graphics graphics)
    target_link_libraries(sparkle_graphics INTERFACE
        sparkle_application
        sparkle_engine
        sparkle_gpu
        sparkle_ui
    )

    target_link_libraries(sparkle_all INTERFACE sparkle_graphics)

    # Existing package umbrella name: sparkle::widget covers the full UI layer.
    sparkle_add_interface_module(sparkle_widget widget)
    target_link_libraries(sparkle_widget INTERFACE sparkle_ui)

    sparkle_add_interface_module(sparkle sparkle)
    target_link_libraries(sparkle INTERFACE
        sparkle_graphics
        sparkle_simulation
    )
endif()

# Legacy module aliases kept for source-compatible test targets.
# These aliases are only needed in the build tree.
add_library(sparkle::base ALIAS sparkle_core_base)
add_library(sparkle::type ALIAS sparkle_core_base)
add_library(sparkle::contract ALIAS sparkle_core_base)
add_library(sparkle::container ALIAS sparkle_core_container)
add_library(sparkle::math ALIAS sparkle_core_math)
add_library(sparkle::runtime ALIAS sparkle_core_runtime)
add_library(sparkle::design_pattern ALIAS sparkle_core_patterns)
add_library(sparkle::geometry ALIAS sparkle_core_geometry)
add_library(sparkle::primitive3d ALIAS sparkle_core_geometry)
add_library(sparkle::asset ALIAS sparkle_core_asset)
add_library(sparkle::system ALIAS sparkle_core_cli)
add_library(sparkle::threading ALIAS sparkle_core_threading)
add_library(sparkle::network ALIAS sparkle_engine_network)
add_library(sparkle::simulation_core ALIAS sparkle_engine_ecs)
add_library(sparkle::simulation2d ALIAS sparkle_engine_ecs2d)
add_library(sparkle::simulation3d ALIAS sparkle_engine_ecs3d)
add_library(sparkle::simulation_runtime ALIAS sparkle_engine_runtime)
add_library(sparkle::model3d ALIAS sparkle_engine_model3d)
add_library(sparkle::light ALIAS sparkle_engine_light)
add_library(sparkle::collision ALIAS sparkle_engine_collision)
add_library(sparkle::physics ALIAS sparkle_engine_physics)
add_library(sparkle::voxel ALIAS sparkle_engine_voxel)
add_library(sparkle::world ALIAS sparkle_engine_world)
if(SPARKLE_BUILD_GRAPHICS)
    add_library(sparkle::engine_lighting ALIAS sparkle_engine_lighting)
    add_library(sparkle::engine_runtime ALIAS sparkle_engine_engine_runtime)
    add_library(sparkle::engine_widget ALIAS sparkle_engine_engine_widget)
    add_library(sparkle::shadow_map ALIAS sparkle_engine_shadow)
    add_library(sparkle::rendering ALIAS sparkle_engine_rendering)
    add_library(sparkle::rendering2d ALIAS sparkle_engine_rendering)
    add_library(sparkle::rendering3d ALIAS sparkle_engine_rendering)
    add_library(sparkle::rendering_core ALIAS sparkle_engine_rendering)
    add_library(sparkle::engine_shadow_map ALIAS sparkle_engine_shadow)
    add_library(sparkle::model3d_rendering ALIAS sparkle_engine_rendering)
    add_library(sparkle::voxel_rendering ALIAS sparkle_engine_rendering)
    add_library(sparkle::engine2d ALIAS sparkle_engine_ecs2d)
    add_library(sparkle::engine3d ALIAS sparkle_engine)
endif()

if(SPARKLE_BUILD_TEST_LIBRARY AND NOT SPARKLE_BUILD_GRAPHICS)
    message(FATAL_ERROR "SPARKLE_BUILD_TEST_LIBRARY requires SPARKLE_BUILD_GRAPHICS=ON")
endif()

if(SPARKLE_BUILD_GRAPHICS AND (SPARKLE_BUILD_TEST_LIBRARY OR BUILD_TESTING))
    add_subdirectory(tests/SparkleTestLibrary)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------

set(SPARKLE_COMPILED_TARGETS
    sparkle_core_asset
    sparkle_core_base
    sparkle_core_cli
    sparkle_core_container
    sparkle_core_geometry
    sparkle_core_math
    sparkle_core_patterns
    sparkle_core_runtime
    sparkle_kernel_network
    sparkle_engine_network
    sparkle_engine_ecs
    sparkle_engine_ecs2d
    sparkle_engine_ecs3d
    sparkle_engine_model3d
    sparkle_engine_collision
    sparkle_engine_physics
    sparkle_engine_light
    sparkle_engine_voxel
    sparkle_engine_world
    sparkle_engine_runtime
)
set(SPARKLE_INTERFACE_TARGETS
    sparkle_core
    sparkle_core_threading
    sparkle_kernel
    sparkle_engine_headless
    sparkle_engine
    sparkle_simulation
    sparkle_no_gpu
    sparkle_no_gpu_alias
    sparkle_all
)
if(SPARKLE_BUILD_GRAPHICS)
    list(APPEND SPARKLE_COMPILED_TARGETS
        sparkle_kernel_window
        sparkle_kernel_event
        sparkle_kernel_opengl
        sparkle_kernel_clipboard
        sparkle_gpu_opengl
        sparkle_gpu_resources
        sparkle_gpu_rendering
        sparkle_application_input
        sparkle_application_event
        sparkle_application_widget
        sparkle_application_window
        sparkle_application_runtime
        sparkle_engine_lighting
        sparkle_engine_backend
        sparkle_engine_shadow
        sparkle_engine_rendering
        sparkle_engine_engine_runtime
        sparkle_engine_engine_widget
        sparkle_ui_layout
        sparkle_ui_style
        sparkle_ui_view
        sparkle_ui_widget
    )
    list(APPEND SPARKLE_INTERFACE_TARGETS
        sparkle_gpu
        sparkle_application
        sparkle_application_clipboard
        sparkle_ui
        sparkle_widget
        sparkle_graphics
        sparkle
    )
endif()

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
