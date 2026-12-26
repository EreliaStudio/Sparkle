sparkle_add_static_module(sparkle_core_base core::base
    "${PROJECT_SOURCE_DIR}/src/core/base/exception.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/base/file_utils.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/base/uuid.cpp"
)

sparkle_add_module_headers(sparkle_core_base
    "include/core/base/activation_status.hpp"
    "include/core/base/alignment.hpp"
    "include/core/base/color.hpp"
    "include/core/base/concept.hpp"
    "include/core/base/contract_provider.hpp"
    "include/core/base/exception.hpp"
    "include/core/base/file_utils.hpp"
    "include/core/base/focus_mode.hpp"
    "include/core/base/life_cycle.hpp"
    "include/core/base/orientation.hpp"
    "include/core/base/uuid.hpp"
)

sparkle_register_module_tests(sparkle_core_base)
