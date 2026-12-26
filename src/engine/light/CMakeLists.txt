sparkle_add_static_module(sparkle_engine_light engine::light
    "${PROJECT_SOURCE_DIR}/src/engine/light/channel.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/contributor.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/directional.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/frustum.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/point.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/prioritizer.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/scene.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/light/spot.cpp"
)

sparkle_link_libraries(sparkle_engine_light PUBLIC sparkle_core_base sparkle_core_geometry sparkle_core_math sparkle_engine_ecs sparkle_engine_ecs3d)

sparkle_add_module_headers(sparkle_engine_light
    "include/engine/light/channel.hpp"
    "include/engine/light/constants.hpp"
    "include/engine/light/contributor.hpp"
    "include/engine/light/directional.hpp"
    "include/engine/light/frustum.hpp"
    "include/engine/light/point.hpp"
    "include/engine/light/prioritizer.hpp"
    "include/engine/light/scene.hpp"
    "include/engine/light/selection.hpp"
    "include/engine/light/shadow_filter.hpp"
    "include/engine/light/spot.hpp"
)

sparkle_add_module_owned_files(sparkle_engine_light private-header
    "src/engine/light/local_light_math.hpp"
)

sparkle_register_module_tests(sparkle_engine_light)
