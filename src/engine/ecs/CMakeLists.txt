sparkle_add_static_module(sparkle_engine_ecs engine::ecs
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/behaviour.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/client_entity_hierarchy.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/component.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/entity.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/entity_attachment.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/entity_hierarchy.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/publishable_behaviour.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/publishable_component.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/publishable_entity.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/server_entity_hierarchy.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/services.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/simulation.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/ecs/system.cpp"
)

sparkle_link_libraries(sparkle_engine_ecs PUBLIC sparkle_core_base sparkle_core_container sparkle_core_geometry sparkle_core_math sparkle_core_patterns sparkle_core_runtime sparkle_core_threading sparkle_engine_network)

sparkle_register_module_tests()
