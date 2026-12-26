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

sparkle_add_module_headers(sparkle_engine_collision
    "include/engine/collision/collider.hpp"
    "include/engine/collision/composite_collider.hpp"
    "include/engine/collision/constants.hpp"
    "include/engine/collision/contact_tracker.hpp"
    "include/engine/collision/hit.hpp"
    "include/engine/collision/mesh_collider.hpp"
    "include/engine/collision/mesh_intersection.hpp"
    "include/engine/collision/model_3d_collider.hpp"
    "include/engine/collision/penetration_solver.hpp"
    "include/engine/collision/shape_cast.hpp"
    "include/engine/collision/spatial_query_services.hpp"
)

sparkle_add_module_owned_files(sparkle_engine_collision private-header
    "src/engine/collision/convex_contact.hpp"
    "src/engine/collision/mesh_contact.hpp"
    "src/engine/collision/primitive_bounds.hpp"
    "src/engine/collision/shape_cast_algorithm.hpp"
)

sparkle_register_module_tests(sparkle_engine_collision)
