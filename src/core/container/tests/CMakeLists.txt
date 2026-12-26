sparkle_add_core_test_suite(sparkle_tests_core_container
    MODULE_LABEL module-core-container
    MODULE_TARGET sparkle_core_container
    PREFIX Core.Container
    SOURCES
        double_buffer_test.cpp
        byte_view_test.cpp
        cached_data_test.cpp
        capacity_pool_test.cpp
        data_model_test.cpp
        flags_test.cpp
        histogram_test.cpp
        json_catalog_test.cpp
        json_loader_test.cpp
        json_reader_test.cpp
        json_value_test.cpp
        polymorphic_container_test.cpp
        pool_life_cycle_test.cpp
        pool_test.cpp
        priority_queue_test.cpp
        protected_data_test.cpp
        rolling_statistic_test.cpp
        thread_safe_collection_test.cpp
        thread_safe_fifo_test.cpp
        thread_safe_queue_test.cpp
        thread_safe_set_test.cpp
        thread_safe_slot_test.cpp
    LINKS sparkle::core::container sparkle::core::base
)
sparkle_discover_core_suite(sparkle_tests_core_container)
