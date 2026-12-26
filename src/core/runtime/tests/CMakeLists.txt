sparkle_add_core_test_suite(sparkle_tests_core_runtime
    MODULE_LABEL module-core-runtime
    MODULE_TARGET sparkle_core_runtime
    PREFIX Core.Runtime
    SOURCES
        exception_test.cpp
        logger_output_test.cpp
        logger_stream_test.cpp
        logger_test.cpp
        profiler_test.cpp
        timer_test.cpp
        update_context_test.cpp
    LINKS sparkle::core::runtime
)
sparkle_discover_core_suite(sparkle_tests_core_runtime)
