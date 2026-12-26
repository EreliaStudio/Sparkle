sparkle_add_static_module(sparkle_engine_ecs2d engine::ecs2d
    "${PROJECT_SOURCE_DIR}/src/engine/ecs2d/behaviour2d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs2d/component2d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs2d/entity2d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs2d/publishable_entity2d.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs2d/transform2d.cpp"
)

sparkle_link_libraries(sparkle_engine_ecs2d PUBLIC sparkle_engine_ecs)

sparkle_add_module_headers(sparkle_engine_ecs2d
    "include/engine/ecs2d/behaviour2d.hpp"
    "include/engine/ecs2d/component2d.hpp"
    "include/engine/ecs2d/entity2d.hpp"
    "include/engine/ecs2d/publishable_entity2d.hpp"
    "include/engine/ecs2d/transform2d.hpp"
)

sparkle_register_module_tests(sparkle_engine_ecs2d)
