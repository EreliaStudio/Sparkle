sparkle_add_static_module(sparkle_engine_ecs3d engine::ecs3d
    "${PROJECT_SOURCE_DIR}/src/engine/ecs3d/behaviour3d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs3d/component3d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs3d/entity3d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs3d/publishable_entity3d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs3d/transform3d.cpp"
)

sparkle_link_libraries(sparkle_engine_ecs3d PUBLIC sparkle_engine_ecs)

sparkle_add_module_headers(sparkle_engine_ecs3d
    "include/engine/ecs3d/behaviour3d.hpp"
    "include/engine/ecs3d/component3d.hpp"
    "include/engine/ecs3d/entity3d.hpp"
    "include/engine/ecs3d/publishable_entity3d.hpp"
    "include/engine/ecs3d/transform3d.hpp"
)

sparkle_register_module_tests(sparkle_engine_ecs3d)
