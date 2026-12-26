sparkle_add_static_module(sparkle_engine_model3d engine::model3d
    "${PROJECT_SOURCE_DIR}/src/engine/model3d/animation.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/model3d/animator.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/model3d/blueprint.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/model3d/blueprint_element.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/model3d/object_attachment_node.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/model3d/object_base.cpp"
)

sparkle_link_libraries(sparkle_engine_model3d PUBLIC sparkle_core_base sparkle_core_container sparkle_core_geometry sparkle_core_math sparkle_core_patterns)

sparkle_add_module_headers(sparkle_engine_model3d
    "include/engine/model3d/animation.hpp"
    "include/engine/model3d/animator.hpp"
    "include/engine/model3d/blueprint.hpp"
    "include/engine/model3d/object_base.hpp"
)

sparkle_register_module_tests(sparkle_engine_model3d)
