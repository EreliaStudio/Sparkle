sparkle_add_static_module(sparkle_core_runtime core::runtime
    "${PROJECT_SOURCE_DIR}/src/core/runtime/exception_logging.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/runtime/logger.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/runtime/profiler.cpp"
)

sparkle_link_libraries(sparkle_core_runtime PUBLIC sparkle_core_base sparkle_core_container)

sparkle_add_module_headers(sparkle_core_runtime
    "include/core/runtime/chronometer.hpp"
    "include/core/runtime/controlled_timer.hpp"
    "include/core/runtime/logger.hpp"
    "include/core/runtime/profiler.hpp"
    "include/core/runtime/system_timer.hpp"
    "include/core/runtime/timer.hpp"
    "include/core/runtime/update_context.hpp"
)

sparkle_register_module_tests(sparkle_core_runtime)
