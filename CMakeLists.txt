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

# Core leaf modules. Dependencies follow the actual public includes rather
# than the historical monolithic sparkle_core target.
sparkle_add_static_module(sparkle_base base
    "src/base/exception.cpp"
    "src/base/file_utils.cpp"
)

sparkle_add_static_module(sparkle_type type
    "src/type/uuid.cpp"
)

sparkle_add_interface_module(sparkle_contract contract)

sparkle_add_static_module(sparkle_container container
    "src/container/json/json_object.cpp"
    "src/container/json/json_reader.cpp"
)
target_link_libraries(sparkle_container PUBLIC sparkle_contract sparkle_base)

sparkle_add_static_module(sparkle_math math
    "src/math/perlin.cpp"
    "src/math/quaternion.cpp"
    "src/math/rect2d.cpp"
)
target_link_libraries(sparkle_math PUBLIC sparkle_container sparkle_base)

sparkle_add_static_module(sparkle_interface interface
    "src/interface/input/controller.cpp"
    "src/interface/input/keyboard.cpp"
    "src/interface/input/mouse.cpp"
)
target_link_libraries(sparkle_interface PUBLIC sparkle_math)

sparkle_add_static_module(sparkle_runtime runtime
    "src/runtime/exception_logging.cpp"
    "src/runtime/logger.cpp"
    "src/runtime/profiler.cpp"
)
target_link_libraries(sparkle_runtime
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
)

sparkle_add_static_module(sparkle_design_pattern design_pattern
    "src/design_pattern/publishable.cpp"
    "src/design_pattern/trait/activable_trait.cpp"
    "src/design_pattern/trait/name_trait.cpp"
    "src/design_pattern/trait/resizeable_trait.cpp"
    "src/design_pattern/trait/versioned_trait.cpp"
)
target_link_libraries(sparkle_design_pattern
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
        sparkle_math
        sparkle_type
        sparkle_runtime
)

sparkle_add_static_module(sparkle_geometry geometry
    "src/geometry/bvh.cpp"
    "src/geometry/camera_3d.cpp"
    "src/geometry/mesh_bvh.cpp"
    "src/geometry/mesh_optimizer.cpp"
)
target_link_libraries(sparkle_geometry
    PUBLIC
        sparkle_container
        sparkle_contract
        sparkle_base
        sparkle_math
        sparkle_type
)

sparkle_add_static_module(sparkle_primitive3d primitive3d
    "src/primitive3d/mesh.cpp"
)
target_link_libraries(sparkle_primitive3d PUBLIC sparkle_geometry)

sparkle_add_static_module(sparkle_asset asset
    "src/asset/manager.cpp"
)
target_link_libraries(sparkle_asset PUBLIC sparkle_container sparkle_base)

sparkle_add_static_module(sparkle_system system
    "src/system/argument_parser.cpp"
    "src/system/command_parser.cpp"
    "src/system/translator.cpp"
)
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
    sparkle_interface
    sparkle_math
    sparkle_primitive3d
    sparkle_runtime
    sparkle_system
    sparkle_threading
    sparkle_type
)
sparkle_add_interface_module(sparkle_core core)
target_link_libraries(sparkle_core INTERFACE ${SPARKLE_CORE_LEAF_TARGETS})

sparkle_add_static_module(sparkle_network network
    "src/network/client.cpp"
    "src/network/connection.cpp"
    "src/network/internal/acknowledgment_deadlines.cpp"
    "src/network/internal/client_handshake.cpp"
    "src/network/internal/client_reception.cpp"
    "src/network/internal/client_session.cpp"
    "src/network/internal/client_transmission.cpp"
    "src/network/internal/command_budget.cpp"
    "src/network/internal/exception_reporting.cpp"
    "src/network/internal/handshake.cpp"
    "src/network/internal/handshake_deadline.cpp"
    "src/network/internal/outgoing_reservation.cpp"
    "src/network/internal/page_reassembler.cpp"
    "src/network/internal/page_scheduler.cpp"
    "src/network/internal/reassembly_budget.cpp"
    "src/network/internal/retired_transfer_ids.cpp"
    "src/network/internal/server_backend.cpp"
    "src/network/internal/server_backend_epoll.cpp"
    "src/network/internal/server_backend_iocp.cpp"
    "src/network/internal/server_handshake.cpp"
    "src/network/internal/server_send_batch.cpp"
    "src/network/internal/socket.cpp"
    "src/network/internal/transfer_reception.cpp"
    "src/network/internal/transfer_response.cpp"
    "src/network/internal/transfer_sender.cpp"
    "src/network/local_node.cpp"
    "src/network/message.cpp"
    "src/network/node_router.cpp"
    "src/network/remote_node.cpp"
    "src/network/remote_node_endpoint.cpp"
    "src/network/server.cpp"
    "src/network/transfer.cpp"
)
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

sparkle_add_static_module(sparkle_simulation_core simulation_core
    "src/simulation/behaviour.cpp"
    "src/simulation/client_entity_hierarchy.cpp"
    "src/simulation/component.cpp"
    "src/simulation/entity.cpp"
    "src/simulation/entity_attachment.cpp"
    "src/simulation/entity_hierarchy.cpp"
    "src/simulation/publishable_behaviour.cpp"
    "src/simulation/publishable_component.cpp"
    "src/simulation/publishable_entity.cpp"
    "src/simulation/server_entity_hierarchy.cpp"
    "src/simulation/services.cpp"
    "src/simulation/simulation.cpp"
    "src/simulation/system.cpp"
)
target_link_libraries(sparkle_simulation_core
    PUBLIC
        sparkle_network
        sparkle_base
        sparkle_container
        sparkle_contract
        sparkle_design_pattern
        sparkle_geometry
        sparkle_math
        sparkle_runtime
        sparkle_threading
        sparkle_type
)

sparkle_add_static_module(sparkle_simulation2d simulation2d
    "src/simulation/behaviour2d.cpp"
    "src/simulation/component2d.cpp"
    "src/simulation/entity2d.cpp"
    "src/simulation/publishable_entity2d.cpp"
    "src/simulation/transform2d.cpp"
)
target_link_libraries(sparkle_simulation2d PUBLIC sparkle_simulation_core)

sparkle_add_static_module(sparkle_simulation3d simulation3d
    "src/simulation/behaviour3d.cpp"
    "src/simulation/component3d.cpp"
    "src/simulation/entity3d.cpp"
    "src/simulation/publishable_entity3d.cpp"
    "src/simulation/transform3d.cpp"
)
target_link_libraries(sparkle_simulation3d PUBLIC sparkle_simulation_core)

sparkle_add_static_module(sparkle_model3d model3d
    "src/simulation/model3d/animation.cpp"
    "src/simulation/model3d/animator.cpp"
    "src/simulation/model3d/blueprint.cpp"
    "src/simulation/model3d/blueprint_element.cpp"
    "src/simulation/model3d/object_attachment_node.cpp"
    "src/simulation/model3d/object_base.cpp"
)
target_link_libraries(sparkle_model3d
    PUBLIC
        sparkle_base
        sparkle_container
        sparkle_contract
        sparkle_design_pattern
        sparkle_geometry
        sparkle_math
)

sparkle_add_static_module(sparkle_light light
    "src/simulation/light/contributor.cpp"
    "src/simulation/light/directional.cpp"
    "src/simulation/light/frustum.cpp"
    "src/simulation/light/point.cpp"
    "src/simulation/light/prioritizer.cpp"
    "src/simulation/light/spot.cpp"
)
target_link_libraries(sparkle_light PUBLIC sparkle_simulation3d)

sparkle_add_static_module(sparkle_collision collision
    "src/simulation/collision/angular_shape_cast.cpp"
    "src/simulation/collision/angular_shape_cast_service.cpp"
    "src/simulation/collision/collider.cpp"
    "src/simulation/collision/collider_contacts.cpp"
    "src/simulation/collision/collider_query_service.cpp"
    "src/simulation/collision/composite_collider.cpp"
    "src/simulation/collision/intersection_service.cpp"
    "src/simulation/collision/mesh_collider.cpp"
    "src/simulation/collision/mesh_contact.cpp"
    "src/simulation/collision/mesh_intersection.cpp"
    "src/simulation/collision/model_3d_collider.cpp"
    "src/simulation/collision/penetration_solver.cpp"
    "src/simulation/collision/raycast_service.cpp"
    "src/simulation/collision/shape_cast_service.cpp"
)
target_link_libraries(sparkle_collision PUBLIC sparkle_simulation3d sparkle_model3d)

sparkle_add_static_module(sparkle_physics physics
    "src/simulation/physics/physics_component3d.cpp"
    "src/simulation/physics/physics_system3d.cpp"
)
target_link_libraries(sparkle_physics PUBLIC sparkle_collision sparkle_simulation3d)

sparkle_add_static_module(sparkle_voxel voxel
    "src/simulation/voxel/cell.cpp"
    "src/simulation/voxel/definition.cpp"
    "src/simulation/voxel/definition_builder.cpp"
    "src/simulation/voxel/definition_registry.cpp"
    "src/simulation/voxel/geometry.cpp"
    "src/simulation/voxel/mesher.cpp"
    "src/simulation/voxel/occlusion/algorithm.cpp"
    "src/simulation/voxel/occlusion/cache.cpp"
    "src/simulation/voxel/occlusion/result.cpp"
    "src/simulation/voxel/prefab.cpp"
    "src/simulation/voxel/shape.cpp"
    "src/simulation/voxel/shape_registry.cpp"
    "src/simulation/voxel/volume.cpp"
    "src/simulation/voxel/volume_packed_cell.cpp"
)
target_link_libraries(sparkle_voxel
    PUBLIC
        sparkle_network
        sparkle_base
        sparkle_container
        sparkle_geometry
        sparkle_math
        sparkle_runtime
)

sparkle_add_static_module(sparkle_world world
    "src/simulation/world/chunk_interest.cpp"
    "src/simulation/world/prefab_distribution.cpp"
    "src/simulation/world/world_observer.cpp"
)
target_link_libraries(sparkle_world
    PUBLIC
        sparkle_collision
        sparkle_physics
        sparkle_simulation3d
        sparkle_voxel
)

sparkle_add_static_module(sparkle_simulation_runtime simulation_runtime
    "src/simulation/runtime/simulation_runtime.cpp"
)
target_link_libraries(sparkle_simulation_runtime PUBLIC sparkle_network sparkle_simulation_core sparkle_collision sparkle_light)

sparkle_add_interface_module(sparkle_simulation simulation)
target_link_libraries(sparkle_simulation INTERFACE
    sparkle_core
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

    if(WIN32)
        sparkle_add_static_module(sparkle_platform_win32 platform_win32
            "src/platform/win32/message_queue.cpp"
            "src/platform/win32/platform_window.cpp"
            "src/platform/win32/wake_event.cpp"
            "src/platform/win32/window.cpp"
        )
        target_link_libraries(sparkle_platform_win32 PUBLIC sparkle_interface PRIVATE user32)
        set(SPARKLE_PLATFORM_BACKEND sparkle_platform_win32)
        set(SPARKLE_WINDOW_SURFACE_SOURCE "src/gpu/window_surface_win32.cpp")
    elseif(UNIX AND NOT APPLE)
        find_package(X11 REQUIRED)
        sparkle_add_static_module(sparkle_platform_x11 platform_x11
            "src/platform/x11/connection.cpp"
            "src/platform/x11/message_queue.cpp"
            "src/platform/x11/wake_event.cpp"
            "src/platform/x11/window.cpp"
        )
        target_link_libraries(sparkle_platform_x11 PUBLIC sparkle_interface PRIVATE X11::X11)
        set(SPARKLE_PLATFORM_BACKEND sparkle_platform_x11)
        set(SPARKLE_WINDOW_SURFACE_SOURCE "src/gpu/window_surface_x11.cpp")
    else()
        message(FATAL_ERROR "Unsupported platform for Sparkle graphics")
    endif()
    sparkle_add_interface_module(sparkle_platform platform)
    target_link_libraries(sparkle_platform INTERFACE ${SPARKLE_PLATFORM_BACKEND})

    sparkle_add_static_module(sparkle_gpu gpu
        "src/gpu/font.cpp"
        "src/gpu/font_true_type.cpp"
        "src/gpu/image.cpp"
        "src/gpu/material.cpp"
        "src/gpu/material_factory.cpp"
        "src/gpu/mesh/vertex_layouts.cpp"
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
        "src/gpu/palette.cpp"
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
        "src/gpu/sprite_sheet.cpp"
        "src/gpu/sprite_sheet_factory.cpp"
        "${SPARKLE_WINDOW_SURFACE_SOURCE}"
        "src/gpu/window_surface_render_target.cpp"
    )
    target_include_directories(sparkle_gpu PRIVATE ${Stb_INCLUDE_DIR})
    target_link_libraries(sparkle_gpu
        PUBLIC
            sparkle_asset
            sparkle_base
            sparkle_container
            sparkle_contract
            sparkle_design_pattern
            sparkle_geometry
            sparkle_math
            sparkle_runtime
            sparkle_type
            sparkle_platform
            GLEW::GLEW
            OpenGL::GL
    )
    if(WIN32)
        target_link_libraries(sparkle_gpu PRIVATE user32)
    endif()
    if(UNIX AND NOT APPLE)
        target_link_libraries(sparkle_gpu PRIVATE OpenGL::GL X11::X11)
    endif()

    sparkle_embed_resources(
        TARGET sparkle_gpu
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

    sparkle_add_static_module(sparkle_application application
        "src/application/application.cpp"
        "src/application/application_impl.cpp"
        "src/application/application_platform_runtime.cpp"
        "src/application/application_render_runtime.cpp"
        "src/application/application_update_runtime.cpp"
        "src/application/event/event.cpp"
        "src/application/event/event_dispatcher.cpp"
        "src/application/platform/clipboard.cpp"
        "src/application/widget.cpp"
        "src/application/window.cpp"
        "src/application/window_native.cpp"
        "src/application/window_state.cpp"
    )
    target_link_libraries(sparkle_application PUBLIC sparkle_gpu sparkle_platform sparkle_threading sparkle_interface)
    if(WIN32)
        target_link_libraries(sparkle_application PRIVATE user32)
    endif()

    sparkle_add_static_module(sparkle_widget widget
        "src/widget/layout/form_layout.cpp"
        "src/widget/layout/grid_layout.cpp"
        "src/widget/layout/layout.cpp"
        "src/widget/text_model_view.cpp"
        "src/widget/widget/animation_label.cpp"
        "src/widget/widget/check_box.cpp"
        "src/widget/widget/checkable_icon_button.cpp"
        "src/widget/widget/combo_box.cpp"
        "src/widget/widget/command_panel.cpp"
        "src/widget/widget/container_widget.cpp"
        "src/widget/widget/debug_overlay.cpp"
        "src/widget/widget/dynamic_text_label.cpp"
        "src/widget/widget/icon_button.cpp"
        "src/widget/widget/image_label.cpp"
        "src/widget/widget/interface_window.cpp"
        "src/widget/widget/menu_bar.cpp"
        "src/widget/widget/message_box.cpp"
        "src/widget/widget/panel.cpp"
        "src/widget/widget/popup_widget.cpp"
        "src/widget/widget/progress_bar.cpp"
        "src/widget/widget/prompt_panel.cpp"
        "src/widget/widget/push_button.cpp"
        "src/widget/widget/radio_button.cpp"
        "src/widget/widget/scalable_widget.cpp"
        "src/widget/widget/screen.cpp"
        "src/widget/widget/scroll_area.cpp"
        "src/widget/widget/scroll_bar.cpp"
        "src/widget/widget/slider_bar.cpp"
        "src/widget/widget/spacer_widget.cpp"
        "src/widget/widget/tab_widget.cpp"
        "src/widget/widget/text_area.cpp"
        "src/widget/widget/text_edit.cpp"
        "src/widget/widget/text_label.cpp"
        "src/widget/widget/toggle_switch.cpp"
        "src/widget/widget/tooltip.cpp"
        "src/widget/widget_style.cpp"
    )
    target_link_libraries(sparkle_widget PUBLIC sparkle_application)

    sparkle_embed_resources(
        TARGET sparkle_widget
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

    sparkle_add_static_module(sparkle_shadow_map shadow_map
        "src/engine/shadow_map/contributor.cpp"
        "src/engine/shadow_map/projection.cpp"
        "src/engine/shadow_map/result_collection.cpp"
    )
    target_link_libraries(sparkle_shadow_map
        PUBLIC
            sparkle_container
            sparkle_geometry
            sparkle_gpu
            sparkle_light
            sparkle_simulation3d
            sparkle_type
    )

    sparkle_add_static_module(sparkle_engine_lighting engine_lighting
        "src/engine/light/channel.cpp"
        "src/engine/lighting/system.cpp"
    )
    target_link_libraries(sparkle_engine_lighting
        PUBLIC
            sparkle_gpu
            sparkle_light
            sparkle_shadow_map
    )

    sparkle_add_static_module(sparkle_rendering_core rendering_core
        "src/engine/rendering/ambient_light.cpp"
        "src/engine/rendering/camera_component3d.cpp"
        "src/engine/rendering/command/camera_uniform_render_command.cpp"
        "src/engine/rendering/command/draw_engine_view_command.cpp"
        "src/engine/rendering/command/engine_view_composition_command.cpp"
        "src/engine/rendering/command/engine_view_pass_command.cpp"
        "src/engine/rendering/command/execute_engine_view_command.cpp"
        "src/engine/rendering/engine_view.cpp"
    )
    target_link_libraries(sparkle_rendering_core
        PUBLIC
            sparkle_application
            sparkle_collision
            sparkle_engine_lighting
            sparkle_gpu
            sparkle_light
            sparkle_shadow_map
            sparkle_simulation_core
            sparkle_simulation3d
    )

    sparkle_add_interface_module(sparkle_rendering2d rendering2d)
    target_link_libraries(sparkle_rendering2d INTERFACE
        sparkle_rendering_core
        sparkle_simulation2d
    )

    sparkle_add_static_module(sparkle_rendering3d rendering3d
        "src/engine/rendering3d/bounding_box_renderer.cpp"
        "src/engine/rendering3d/collider_renderer.cpp"
        "src/engine/rendering3d/color_mesh_3d_renderer.cpp"
        "src/engine/rendering3d/command/draw_skybox_command.cpp"
        "src/engine/rendering3d/line_renderer_3d.cpp"
        "src/engine/rendering3d/ray_renderer.cpp"
        "src/engine/rendering3d/shape_cast_renderer.cpp"
        "src/engine/rendering3d/skybox.cpp"
        "src/engine/rendering3d/transform_gizmo_3d.cpp"
    )
    target_link_libraries(sparkle_rendering3d
        PUBLIC
            sparkle_collision
            sparkle_engine_lighting
            sparkle_geometry
            sparkle_gpu
            sparkle_rendering_core
            sparkle_simulation3d
    )

    sparkle_add_interface_module(sparkle_rendering rendering)
    target_link_libraries(sparkle_rendering INTERFACE
        sparkle_rendering_core
        sparkle_rendering2d
        sparkle_rendering3d
    )

    sparkle_add_static_module(sparkle_engine_shadow_map engine_shadow_map
        "src/engine/shadow_map/rendering_system.cpp"
    )
    target_link_libraries(sparkle_engine_shadow_map
        PUBLIC
            sparkle_engine_lighting
            sparkle_rendering_core
            sparkle_shadow_map
    )

    sparkle_add_interface_module(sparkle_model3d_rendering model3d_rendering)
    target_link_libraries(sparkle_model3d_rendering INTERFACE
        sparkle_model3d
        sparkle_rendering_core
        sparkle_rendering3d
        sparkle_simulation3d
    )

    sparkle_add_static_module(sparkle_voxel_rendering voxel_rendering
        "src/engine/voxel/draw_voxel_command.cpp"
        "src/engine/voxel/graphics.cpp"
        "src/engine/voxel/model_3d.cpp"
        "src/engine/voxel/palette.cpp"
        "src/engine/voxel/renderer.cpp"
        "src/engine/voxel/rendering_system.cpp"
    )
    target_link_libraries(sparkle_voxel_rendering
        PUBLIC
            sparkle_engine_lighting
            sparkle_engine_runtime
            sparkle_engine_shadow_map
            sparkle_model3d_rendering
            sparkle_rendering_core
            sparkle_rendering3d
            sparkle_simulation3d
            sparkle_voxel
            sparkle_world
    )

    sparkle_add_static_module(sparkle_engine_runtime engine_runtime
        "src/engine/engine.cpp"
    )
    target_link_libraries(sparkle_engine_runtime
        PUBLIC
            sparkle_engine_lighting
            sparkle_engine_shadow_map
            sparkle_rendering_core
            sparkle_simulation_core
            sparkle_simulation3d
            sparkle_simulation_runtime
            sparkle_light
    )

    sparkle_add_static_module(sparkle_engine_widget engine_widget
        "src/engine/engine_widget.cpp"
    )
    target_link_libraries(sparkle_engine_widget
        PUBLIC
            sparkle_engine_runtime
            sparkle_widget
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
        sparkle_rendering_core
        sparkle_rendering3d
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
    target_link_libraries(sparkle_graphics INTERFACE sparkle_engine sparkle_simulation)
    target_link_libraries(sparkle_all INTERFACE sparkle_graphics)

    sparkle_add_interface_module(sparkle sparkle)
    target_link_libraries(sparkle INTERFACE sparkle_graphics sparkle_simulation)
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

set(SPARKLE_CORE_COMPILED_TARGETS
    sparkle_asset
    sparkle_container
    sparkle_base
    sparkle_design_pattern
    sparkle_geometry
    sparkle_interface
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
            ${SPARKLE_PLATFORM_BACKEND}
            sparkle_gpu
            sparkle_application
            sparkle_widget
            sparkle_shadow_map
            sparkle_rendering_core
            sparkle_rendering3d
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
            sparkle_platform
            sparkle_model3d_rendering
            sparkle_rendering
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
