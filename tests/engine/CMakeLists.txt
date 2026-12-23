add_subdirectory(network)
add_subdirectory(ecs)
add_subdirectory(ecs2d)
add_subdirectory(ecs3d)
add_subdirectory(model3d)
add_subdirectory(light)
add_subdirectory(collision)
add_subdirectory(physics)
add_subdirectory(voxel)
add_subdirectory(world)
add_subdirectory(runtime)

set(SPARKLE_ENGINE_TEST_TARGETS
    sparkle_tests_engine_network
    sparkle_tests_engine_ecs
    sparkle_tests_engine_ecs2d
    sparkle_tests_engine_ecs3d
    sparkle_tests_engine_model3d
    sparkle_tests_engine_light
    sparkle_tests_engine_collision
    sparkle_tests_engine_physics
    sparkle_tests_engine_voxel
    sparkle_tests_engine_world
    sparkle_tests_engine_runtime
)

if(SPARKLE_BUILD_GRAPHICS)
    add_subdirectory(lighting)
    add_subdirectory(shadow)
    add_subdirectory(backend)
    add_subdirectory(rendering)
    add_subdirectory(engine_runtime)
    add_subdirectory(engine_widget)
    list(APPEND SPARKLE_ENGINE_TEST_TARGETS
        sparkle_tests_engine_lighting
        sparkle_tests_engine_shadow
        sparkle_tests_engine_backend
        sparkle_tests_engine_rendering
        sparkle_tests_engine_engine_runtime
        sparkle_tests_engine_engine_widget
    )
endif()

add_custom_target(SparkleEngineTests DEPENDS ${SPARKLE_ENGINE_TEST_TARGETS})
