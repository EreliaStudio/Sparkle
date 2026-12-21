# Register non-overlapping GoogleTest partitions with explicit CTest labels.
# Keep the original test names and individual test processes.
include(GoogleTest)

# Generation profiling is test-only instrumentation; keep it out of the public
# target interface so installed packages do not inherit a test build definition.
add_compile_definitions(SPARKLE_ENABLE_GENERATION_PROFILING)

function(sparkle_discover_category target prefix filter labels)
    string(REPLACE ";" "\\;" escapedLabels "${labels}")
    gtest_discover_tests(${target}
        TEST_PREFIX "${prefix}."
        TEST_FILTER "${filter}"
        PROPERTIES LABELS "${escapedLabels}" ${ARGN}
    )
endfunction()

add_subdirectory(Core)

if(SPARKLE_BUILD_GRAPHICS)
    add_subdirectory(Graphics)
endif()

add_subdirectory(PublicHeaders)
add_dependencies(SparkleCoreTestSuites SparklePublicHeaderChecks)
if(TARGET SparkleGraphicsTestSuites)
    add_dependencies(SparkleGraphicsTestSuites SparklePublicHeaderChecks)
endif()
