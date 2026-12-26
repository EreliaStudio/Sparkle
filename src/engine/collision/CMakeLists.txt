sparkle_add_static_module(sparkle_engine_collision engine::collision
    "${PROJECT_SOURCE_DIR}/src/engine/collision/angular_shape_cast.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/angular_shape_cast_service.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/collider.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/collider_contacts.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/collider_broad_phase_service.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/composite_collider.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/intersection_service.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/mesh_collider.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/mesh_contact.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/mesh_intersection.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/model_3d_collider.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/penetration_solver.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/raycast_service.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/collision/shape_cast_service.cpp"
)

sparkle_link_libraries(sparkle_engine_collision PUBLIC sparkle_core_base sparkle_core_geometry sparkle_core_math sparkle_engine_ecs sparkle_engine_ecs3d sparkle_engine_model3d)

sparkle_register_module_tests()
