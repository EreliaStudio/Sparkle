set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)

add_subdirectory(network)
add_subdirectory(ecs)
add_subdirectory(ecs2d)
add_subdirectory(ecs3d)
add_subdirectory(model3d)
add_subdirectory(collision)
add_subdirectory(physics)
add_subdirectory(light)
add_subdirectory(voxel)
add_subdirectory(world)
add_subdirectory(runtime)

if(SPARKLE_BUILD_GRAPHICS)
    set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)
    add_subdirectory(shadow_data)
    add_subdirectory(lighting)
    add_subdirectory(rendering)
    add_subdirectory(backend)
    add_subdirectory(shadow)
    add_subdirectory(engine_runtime)
    add_subdirectory(engine_widget)
    set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)
endif()

sparkle_add_interface_module(sparkle_engine_headless engine::headless)
sparkle_link_libraries(sparkle_engine_headless INTERFACE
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
sparkle_link_libraries(sparkle_engine INTERFACE sparkle_engine_headless)
if(SPARKLE_BUILD_GRAPHICS)
    sparkle_link_libraries(sparkle_engine INTERFACE
        sparkle_engine_backend
        sparkle_engine_engine_runtime
        sparkle_engine_engine_widget
        sparkle_engine_lighting
        sparkle_engine_rendering
        sparkle_engine_shadow
    )
endif()
