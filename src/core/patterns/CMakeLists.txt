sparkle_add_static_module(sparkle_core_patterns core::patterns
    "${PROJECT_SOURCE_DIR}/src/core/patterns/publishable.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/activable_trait.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/name_trait.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/resizeable_trait.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/patterns/trait/versioned_trait.cpp"
)

sparkle_link_libraries(sparkle_core_patterns
    PUBLIC
        sparkle_core_base
        sparkle_core_container
        sparkle_core_math
        sparkle_core_runtime
)

sparkle_add_module_headers(sparkle_core_patterns
    "include/core/patterns/publishable.hpp"
    "include/core/patterns/singleton.hpp"
    "include/core/patterns/trait/activable_trait.hpp"
    "include/core/patterns/trait/geometry_state_trait.hpp"
    "include/core/patterns/trait/inherence_trait.hpp"
    "include/core/patterns/trait/memento_trait.hpp"
    "include/core/patterns/trait/name_trait.hpp"
    "include/core/patterns/trait/query_source_trait.hpp"
    "include/core/patterns/trait/resizeable_trait.hpp"
    "include/core/patterns/trait/statefull_trait.hpp"
    "include/core/patterns/trait/updatable_by_device_trait.hpp"
    "include/core/patterns/trait/updatable_trait.hpp"
    "include/core/patterns/trait/versioned_trait.hpp"
)

sparkle_register_module_tests(sparkle_core_patterns)
