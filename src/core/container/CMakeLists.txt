sparkle_add_static_module(sparkle_core_container core::container
    "${PROJECT_SOURCE_DIR}/src/core/container/json/json_object.cpp"
    "${PROJECT_SOURCE_DIR}/src/core/container/json/json_reader.cpp"
)

sparkle_link_libraries(sparkle_core_container PUBLIC sparkle_core_base)

sparkle_add_module_headers(sparkle_core_container
    "include/core/container/byte_stream.hpp"
    "include/core/container/byte_view.hpp"
    "include/core/container/cached_data.hpp"
    "include/core/container/capacity_pool.hpp"
    "include/core/container/data_model.hpp"
    "include/core/container/double_buffer.hpp"
    "include/core/container/flags.hpp"
    "include/core/container/histogram.hpp"
    "include/core/container/json/catalog.hpp"
    "include/core/container/json/concepts.hpp"
    "include/core/container/json/error.hpp"
    "include/core/container/json/object.hpp"
    "include/core/container/json/reader.hpp"
    "include/core/container/named_mask.hpp"
    "include/core/container/polymorphic_container.hpp"
    "include/core/container/pool.hpp"
    "include/core/container/priority_queue.hpp"
    "include/core/container/protected_data.hpp"
    "include/core/container/rolling_statistic.hpp"
    "include/core/container/thread_safe_collection.hpp"
    "include/core/container/thread_safe_fifo.hpp"
    "include/core/container/thread_safe_queue.hpp"
    "include/core/container/thread_safe_set.hpp"
    "include/core/container/thread_safe_slot.hpp"
)

sparkle_register_module_tests(sparkle_core_container)
