sparkle_add_static_module(sparkle_engine_runtime engine::runtime
    "${PROJECT_SOURCE_DIR}/src/engine/runtime/simulation_runtime.cpp"
)

sparkle_link_libraries(sparkle_engine_runtime PUBLIC sparkle_core_base sparkle_core_runtime sparkle_engine_collision sparkle_engine_ecs sparkle_engine_light sparkle_engine_network)

sparkle_register_module_tests()
