sparkle_add_core_test_suite(sparkle_tests_core_threading
    MODULE_LABEL module-core-threading
    MODULE_TARGET sparkle_core_threading
    PREFIX Core.Threading
    SOURCES
        worker_pool_routine_stress_test.cpp
        task_group_test.cpp
        task_test.cpp
        task_worker_pool_test.cpp
        worker_pool_routine_test.cpp
    LINKS sparkle::core::threading
)
sparkle_discover_core_suite(sparkle_tests_core_threading)
