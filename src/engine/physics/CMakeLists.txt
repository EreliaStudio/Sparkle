sparkle_add_static_module(sparkle_engine_physics engine::physics
    "${PROJECT_SOURCE_DIR}/src/engine/physics/physics_component3d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/physics/physics_system3d.cpp"
)

sparkle_link_libraries(sparkle_engine_physics
    PUBLIC
        sparkle_engine_collision
        sparkle_engine_ecs
        sparkle_engine_ecs3d
)

sparkle_add_module_headers(sparkle_engine_physics
    "include/engine/physics/physics_component3d.hpp"
    "include/engine/physics/physics_constants.hpp"
    "include/engine/physics/physics_system3d.hpp"
)

sparkle_register_module_tests(sparkle_engine_physics)
